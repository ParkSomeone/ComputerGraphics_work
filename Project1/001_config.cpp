// PDF 마지막 페이지의 OBJ 읽기 예제 구조(Vertex, Face, Model, read_obj_file)를 사용합니다.
// GLFW 창에서 OBJ 메시를 읽고 PDF의 좌표계 변환 행렬로 출력합니다.
// 
//목표
// read_obj로 만든 모델을 base_model로 만들고, VBO,EBO버퍼를 만든다
// 이후 color, mat, axis(기준축)<---무시할것
//
// 
//

#include <GL/glew.h>
#include <GL/glfw3.h>

#include<gl/glm/glm/glm.hpp>
#include<gl/glm/glm/gtc/matrix_transform.hpp>
#include <gl/glm/glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#define MAX_LINE_LENGTH 512
enum class Draw_Type { Points, Triangles, Lines };
enum class Model_Type { Axis, Cube };
enum class Camera_Type { Ortho, Perspective };
// OBJ의 f 레코드: PDF 예제처럼 삼각형을 구성하는 세 정점 "인덱스"를 저장합니다.
struct Tri{
    unsigned int v1, v2, v3;
};

struct Line{
    unsigned int v1, v2;
};

struct Transform_info
{
    glm::vec3 translate{ 0.0f };
    glm::vec3 rotation{ 0.0f };
    glm::vec3 scale{ 1.0f };
};

struct Viewport_info {
    GLint x;            //출력시작값
    GLint y;            
    GLsizei width;      //출력너비,폭
    GLsizei height;
};

struct Camera {
    glm::vec3 eye;
    glm::vec3 at;
    glm::vec3 up;
                //aspect은 camera.viewport에서 구함
    float fov;
    float near;
    float far;
    bool is_on;
    Camera_Type type;
    Viewport_info viewport;
};

// PDF 예제의 모델 컨테이너: 정점 배열/개수와 면 배열/개수를 함께 관리합니다.
//size_t타입: 
struct Model {
    size_t model_num;
    const void* ebo_offset;             //맨 뒤에는 그룹의 마지막 인덱스를 저장해 크기를 구할때(그룹+1-그룹)으로 구하수 있게 함
    size_t vetex_size;                  //각 그룹당 정점 개수
    bool face_on;                       //면의 켜짐 꺼짐
    Draw_Type draw_type;                //그리기타입
    glm::vec3 local_pivot;              //모델좌표계 중심점
    glm::vec3 pivot_offset;             //월드좌표계중심점
    Transform_info transform;           //월드좌표계에서의 모델 변환
    glm::mat4 local_M{ 1.0f };
    glm::mat4 world_M{ 1.0f };
    //parent는 const형식이 알맞을것 같은데 const로 사용할 방법 강구
    Model* parent = nullptr;            //월드좌표계에서 같이 이동할 부모모델, 
};

struct Base_models {
    std::vector<unsigned int> model_offset_list;     //base별 model의 시작지점 저장
    std::vector<size_t>model_vertex_size;
    std::vector<Model_Type>model_type;
    std::vector <glm::vec3> vbo_buffer;                  //vbobuffer
    std::vector<unsigned int> ebo_buffer;                //삼각형을 구성하는 세 정점 "인덱스"를 저장(veo인계 후 비우기)
    std::vector<glm::vec3>min;
    std::vector<glm::vec3>max;
};
GLuint shaderProgramID = 0;
GLuint VAO = 0, VBO_position = 0, EBO_index = 0;
GLuint VAO_color = 1;
// fgets로 읽은 한 줄 끝의 개행 문자를 제거합니다(PDF 예제의 read_newline).
void read_newline(char* str) {
    if (char* pos = std::strchr(str, '\n')) *pos = '\0';
    if (char* pos = std::strchr(str, '\r')) *pos = '\0';
}

// OBJ 면 토큰(예: 7//2, 7/1/2)에서 첫 번째 정점 번호만 읽습니다.
// 이 프로젝트는 텍스처(vt)와 법선(vn)을 렌더링에 사용하지 않으므로 무시합니다.
unsigned int read_position_index(const char* token) {
    char* end = nullptr;
    const unsigned long index = std::strtoul(token, &end, 10);
    if (end == token || index == 0) throw std::runtime_error("OBJ 면 정점 번호가 잘못되었습니다.");
    return static_cast<unsigned int>(index - 1); // OBJ 인덱스는 1부터 시작하므로 C 배열 인덱스로 변환합니다.
}

// PDF 예제처럼 1차 통과에서 v/f 개수를 센 뒤, 2차 통과에서 배열을 채웁니다.
bool read_obj_file(const char* filename, Base_models& models,Model_Type type) {
    // 실행 디렉터리가 달라도 프로젝트 폴더의 cube.obj를 찾습니다.
    std::filesystem::path path(filename);
    if (!std::filesystem::exists(path)) {
        const auto besideSource = std::filesystem::path(__FILE__).parent_path() / filename;
        if (std::filesystem::exists(besideSource)) path = besideSource;
    }
    FILE* file = nullptr;
    if (fopen_s(&file, path.string().c_str(), "r") != 0 || file == nullptr) {
        std::cerr << "OBJ 파일 열기 실패: " << path.string() << '\n';
        return false;
    }

    Model model;
    size_t befor_vbo_size = models.vbo_buffer.size();
    size_t befor_ebo_size = models.ebo_buffer.size();
    size_t vector_offset = models.vbo_buffer.size();
    glm::vec3 min_pos(0.0f);
    glm::vec3 max_pos(0.0f);
    char line[MAX_LINE_LENGTH];
    //(추가)line[0]이 g면 현재 face_count를 face_offset_list에 append
    while (std::fgets(line, sizeof(line), file)) {
        read_newline(line);
        if (line[0] == 'v' && line[1] == ' ') { 
            glm::vec3 vtemp;
            if (sscanf_s(line + 2, "%f %f %f",
                &vtemp.x, &vtemp.y, &vtemp.z) == 3) {      //입력받은값이 3개가 맞으면
                models.vbo_buffer.push_back(vtemp);        //vtemp의 값을 추가
                min_pos.x = (vtemp.x < min_pos.x) ? vtemp.x : min_pos.x;
                max_pos.x = (vtemp.x > max_pos.x) ? vtemp.x : max_pos.x;
                min_pos.y = (vtemp.y < min_pos.y) ? vtemp.y : min_pos.y;
                max_pos.y = (vtemp.y > max_pos.y) ? vtemp.y : max_pos.y;
                min_pos.z = (vtemp.z < min_pos.z) ? vtemp.z : min_pos.z;
                max_pos.z = (vtemp.z > max_pos.z) ? vtemp.z : max_pos.z;
            }
        }


        else if (line[0] == 'f' && line[1] == ' ') {
            char t1[64] = {}, t2[64] = {}, t3[64] = {};
            if (sscanf_s(line + 2, "%63s %63s %63s",
                t1, static_cast<unsigned>(_countof(t1)),
                t2, static_cast<unsigned>(_countof(t2)),
                t3, static_cast<unsigned>(_countof(t3))) == 3) {
                models.ebo_buffer.push_back(read_position_index(t1) + vector_offset);
                models.ebo_buffer.push_back(read_position_index(t2) + vector_offset);
                models.ebo_buffer.push_back(read_position_index(t3) + vector_offset);
            }
        }
        else if (line[0] == 'l' && line[1] == ' ') {
            char t1[64] = {}, t2[64] = {};
            if (sscanf_s(line + 2, "%63s %63s",
                t1, static_cast<unsigned>(_countof(t1)),
                t2, static_cast<unsigned>(_countof(t2))) == 2) {
                models.ebo_buffer.push_back(read_position_index(t1) + vector_offset);
                models.ebo_buffer.push_back(read_position_index(t2) + vector_offset);
            }
        }
        // vt/vn/재질/그룹 데이터는 이 큐브 위치 출력에 불필요해 세지 않습니다.

    }

    if (models.vbo_buffer.size() ==befor_vbo_size || models.ebo_buffer.size() == befor_ebo_size) {
        std::fclose(file);
        std::cerr << "OBJ에 정점 또는 면이 없습니다.\n";
        return false;
    }

    models.model_offset_list.push_back(befor_ebo_size);              //base model의 ebo offset
    models.model_vertex_size.push_back(models.vbo_buffer.size() - befor_vbo_size);
    models.max.push_back(max_pos);
    models.min.push_back(min_pos);
    return true;
}
/*
glm::vec3 local_pivot;              //모델좌표계 중심점
glm::vec3 pivot_offset;             //월드좌표계중심점
Transform_info transform;           //월드좌표계에서의 모델 변환
glm::mat4 local_M{ 1.0f };
glm::mat4 world_M{ 1.0f };
*/

bool add_on_models(const Base_models& base, const Model_Type m_type, const Draw_Type d_type, Model& model) {
    size_t base_num;
    for (base_num = 0; base.model_type[base_num] != m_type; base_num++) {//반복문 조건 이쁘게 다시 만들어보기
        if (base_num >= base.model_offset_list.size()) {
            std::cerr << "not found model_type" << std::endl;
            return false;
        }
    }

    model.model_num = base_num;
    model.ebo_offset = reinterpret_cast<const void*>(base.model_offset_list[base_num] * sizeof(unsigned int));
    model.draw_type = d_type;
    model.vetex_size = base.model_vertex_size[base_num];
    model.face_on = true;

    return true;
}
//
// M(self,world)=M(parent,world)* M(self,transe)*M(self,local)
// 
// M(self,world)                            model.local_M(월드좌표계에 나올 최종 형태이다. 자식모델을 위해 저장한다.)
// M(self,local)=R*S*T(-local_pivot)        model.local_M(모델의 형태를 잡기위해 존재한다. 초기화 이후 건들지 않는다)
// M(self,transe)=R*S*T                     model.transe_form(변환행렬은 저장하지 않고, R,T,S값을 저장한다.)
// M(parent,world)                          model.parent.world_M
// R*S*T(-local_pivot)을 model.local_M에 저장
//

bool init_local_model(Model& model, glm::vec3 axis, glm::vec3 size,glm::vec3 world_pos) {       //axis: 모델의 기준점을 0,0으로 위치하기 위한 변수 pos:모델의 월드좌표계에서 위치한 기준점
    //M=T((−axis*size)+pos)⋅S(size) 월드좌표계초기화
    model.local_pivot = (-axis * size);     //로컬좌표계내의 모델의 피봇 조절

    //로컬좌표계 내에서 초기 변환
    model.local_M = glm::scale(model.local_M, size);
    model.local_M = glm::translate(model.local_M, model.local_pivot);
}

bool init_world_model(Model& model, Model* parent_model,glm::vec3 pos) {
    model.parent = parent_model;
    model.pivot_offset = pos;
    model.parent->local_M* glm::vec4(model.pivot_offset, 1.0f);
}

//
// 이동 회전의 base를 정하는 model의 멤버변수를 추가하고, rotate인자값에서 어떤 값을 참조할것인지 만드는 함수 추가?
// ex)model.move_base_rotate
// bool init_base_rotate(Model&model, glm::bvec3){
// model.move_base_rotate=model.transform*bvec3
// }
// 이후 make_move_value에서 model.transform.rotation를 model.move_base_rotate로 대체
// 


bool model_move(Model& model,glm::bvec3 rotate_axis, glm::vec3 rotate_offset, float speed) {//목표: model.rotate값을 기준으로 어느방향을 정하고,이동값을 구하기
    //쿼터니언이 뭐길래 대체

    //model_transformation함수의 glm::vec3 delta_move인자를 여기서 만든다.
    //model_transformation에서 delta_rotate 적용 후 이 함수를 사용하는가 아니면 이 함수를 먼저 실행해 model_transformation의 인자로 넘기는가
    glm::vec3 base_rotate;
    base_rotate.x = (rotate_axis.x ? model.transform.rotation.x : 0.0f);
    base_rotate.y = (rotate_axis.y ? model.transform.rotation.y : 0.0f);
    base_rotate.z = (rotate_axis.z ? model.transform.rotation.z : 0.0f);
    const glm::vec3 angles = glm::radians(base_rotate + rotate_offset);        //모델이 바라보는 방향과 모델을 기준으로 이동할 방향을 합친다
    glm::mat4 rotate_dir(1.0f);
    rotate_dir = glm::rotate(rotate_dir, angles.x, glm::vec3(1, 0, 0));                     //x축을 기준으로하는 최종이동방향을 구한다
    rotate_dir = glm::rotate(rotate_dir, angles.y, glm::vec3(0, 1, 0));                     //y축을 기준으로하는 최종이동방향을 구한다
    rotate_dir = glm::rotate(rotate_dir, angles.z, glm::vec3(0, 0, 1));                     //z 축을 기준으로하는 최종이동방향을 구한다
    
    const glm::vec3 local_forward (0.0f, 0.0f, 1.0f);       //rotate가 0,0,0이면 z축의 양의 방향으로 이동
                                                            //필요시 model의 멤버변수로 입력할 예정
    glm::vec3 move_dir = glm::normalize(glm::vec3((rotate_dir)*glm::vec4(local_forward, 0.0f)));
    model.transform.translate+= move_dir * speed;
}
bool model_rotate(Model& model, glm::vec3 delta_rotate) {
    model.transform.rotation += delta_rotate;
}
bool model_resize(Model& model, glm::vec3 delta_size) {
    model.transform.scale += delta_size;
}

void return_world_M(Model& model) {
    // R*S*T(-local_pivot)을 model.local_M에 저장
    model.world_M = glm::translate(model.local_M, model.transform.translate);
    model.world_M = glm::scale(model.world_M, model.transform.scale);
    model.world_M = glm::rotate(model.world_M, glm::radians(model.transform.rotation.x), glm::vec3(1, 0, 0));
    model.world_M = glm::rotate(model.world_M, glm::radians(model.transform.rotation.y), glm::vec3(0, 1, 0));
    model.world_M = glm::rotate(model.world_M, glm::radians(model.transform.rotation.z), glm::vec3(0, 0, 1));

    if (model.parent != nullptr) {
        model.world_M = model.parent->world_M * model.world_M;
    }
}

// 셰이더 소스 파일을 읽어 문자열로 반환합니다.
std::string filetobuf(const char* filename) {
    std::filesystem::path path(filename);
    if (!std::filesystem::exists(path)) path = std::filesystem::path(__FILE__).parent_path() / filename;
    std::ifstream file(path);
    if (!file) throw std::runtime_error(std::string("셰이더 파일 열기 실패: ") + path.string());
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

// 셰이더 컴파일과 프로그램 링크를 수행합니다.
GLuint make_shaderProgram() {
    const std::string vertexSource = filetobuf("vertex.glsl");
    const std::string fragmentSource = filetobuf("fragment.glsl");
    auto compile = [](GLenum type, const std::string& source, const char* label) {
        GLuint shader = glCreateShader(type);
        const char* sourcePtr = source.c_str();
        glShaderSource(shader, 1, &sourcePtr, nullptr);
        glCompileShader(shader);
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            GLchar log[1024] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << label << " 컴파일 오류:\n" << log << '\n';
            glDeleteShader(shader);
            throw std::runtime_error("셰이더 컴파일 실패");
        }
        return shader;
        };
    const GLuint vertexShader = compile(GL_VERTEX_SHADER, vertexSource, "Vertex shader");
    const GLuint fragmentShader = compile(GL_FRAGMENT_SHADER, fragmentSource, "Fragment shader");
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        GLchar log[1024] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "셰이더 링크 오류:\n" << log << '\n';
        glDeleteProgram(program);
        throw std::runtime_error("셰이더 프로그램 연결 실패");
    }
    return program;
}

// Model의 정점/면 배열로 VAO, 정점 버퍼, 면별 인덱스 버퍼를 만듭니다.
void InitBuffer(const Base_models& models) {

    // EBO 안에 +X, -X, +Y, -Y, +Z, -Z 순으로 인덱스를 묶어 저장합니다.

    glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);
    glGenBuffers(1, &VBO_position);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_position);
    glBufferData(GL_ARRAY_BUFFER, models.vbo_buffer.size() * sizeof(glm::vec3), models.vbo_buffer.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);

//    glGenVertexArrays(1, &VAO_color);
//    glBindBuffer(GL_ARRAY_BUFFER, VAO_color);
//    glBufferData(GL_ARRAY_BUFFER, sizeof(models.color_buffer), models.color_buffer.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &EBO_index);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO_index);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, models.ebo_buffer.size() * sizeof(unsigned int), models.ebo_buffer.data(), GL_STATIC_DRAW);
}
// PDF의 M, V, P 좌표계 변환을 합성해 셰이더에 전달하고 켜진 면만 그립니다.
void drawScene(int width, int height, const std::vector<Model>& models, const std::vector<Camera>cameras) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    // PDF 예제의 uniform 행렬 전달 방식(glUniformMatrix4fv)을 사용합니다.
    const GLint transformLoc = glGetUniformLocation(shaderProgramID, "transform");
    glBindVertexArray(VAO);



    for (const Camera& camera : cameras) {
        Camera camera;      //for (const Model& model : models)로 대체할 예정
        //카메라 위치와 바라보는 방향
        const glm::mat4 V = glm::lookAt(camera.at, camera.eye, camera.up);
        const float aspect = (camera.viewport.height > 0) ? static_cast<float>(camera.viewport.width) / static_cast<float>(camera.viewport.height) : 1.0f;
        //투영변환
        const glm::mat4 P = glm::perspective(glm::radians(camera.fov), aspect, camera.near, camera.far);

        for (const Model& model : models) {
            const glm::mat4 transform = P * V * model.world_M;
            glUniformMatrix4fv(transformLoc, 1, GL_FALSE, glm::value_ptr(transform));
            if (model.face_on && model.vetex_size > 0) {
                if (model.draw_type == Draw_Type::Lines) { glDrawElements(GL_LINES, model.vetex_size, GL_UNSIGNED_INT, model.ebo_offset); }
                else if (model.draw_type == Draw_Type::Triangles) { glDrawElements(GL_TRIANGLES, model.vetex_size, GL_UNSIGNED_INT, model.ebo_offset); }
            }
        }
    }
}

// 숫자키 1~6은 +X, -X, +Y, -Y, +Z, -Z 면을 각각 토글합니다.
void key_callback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return; // 키를 누르고 있는 동안 반복 전환되지 않도록 최초 누름만 처리합니다.
    std::vector<Model> *models = static_cast<std::vector<Model>*>(glfwGetWindowUserPointer(window));
    std::vector<Model>& model = *models;
    if (model.size() < 1) { return; }
    switch (key) {
    case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        return;
    case GLFW_KEY_1:
        if (model.size() >= 1) { model[0].face_on = !model[0].face_on; }
        break;
    case GLFW_KEY_2:
        if (model.size() >= 2) { model[1].face_on = !model[1].face_on; }
        break;
    case GLFW_KEY_3:
        if (model.size() >= 3) { model[2].face_on = !model[2].face_on; }
        break;
    case GLFW_KEY_4:
        if (model.size() >= 4) { model[3].face_on = !model[3].face_on; }
        break;
    case GLFW_KEY_5:
        if (model.size() >= 5) { model[4].face_on = !model[4].face_on; }
        break;
    case GLFW_KEY_6:
        if (model.size() >= 6) { model[5].face_on = !model[5].face_on; }
        break;
    case GLFW_KEY_W:
        break;
    }
    char temp_key = key;
    std::cout << static_cast<char>(key) << std::endl;
}

bool make_model(const Base_models&, std::vector<Model>&);
bool make_camera(std::vector<Camera>&);

int main() {
    Base_models base;
    std::vector<Model>model_list;
    std::vector<Camera>camera_list;
    if (!glfwInit()) {
        std::cerr << "GLFW 초기화 실패\n";
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(800, 600, "cube.obj", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        std::cerr << "OpenGL 창 생성 실패\n";
        return 1;
    }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window);
        glfwTerminate();
        std::cerr << "GLEW 초기화 실패\n";
        return 1;
    }
    while (glGetError() != GL_NO_ERROR) {} // GLEW 초기화로 남은 오류만 정리합니다.

    try {
        glEnable(GL_DEPTH_TEST); // PDF 설명의 깊이 검사: 가까운 면이 뒤쪽 면보다 앞에 보이게 합니다.
        glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
        glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int w, int h) { glViewport(0, 0, w, h); });
        glfwSetKeyCallback(window, key_callback);
        glfwSetWindowUserPointer(window, &model_list);
        shaderProgramID = make_shaderProgram();
        if (!read_obj_file("axis.txt", base,Model_Type::Axis)) return 1;
//        if (!read_obj_file("axis_color.txt", base,Cube)) return 1;
        if (!read_obj_file("cube.obj",base, Model_Type::Cube)) return 1;
//        if (!read_obj_file("cube_color.txt", models)) return 1;
        InitBuffer(base);

        while (!glfwWindowShouldClose(window)) {
            int width = 0, height = 0;
            glfwGetFramebufferSize(window, &width, &height);
            drawScene(width, height,model_list, camera_list);
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
        glDeleteBuffers(1, &EBO_index);
        glDeleteBuffers(1, &VBO_position);
        glDeleteVertexArrays(1, &VAO);
        glDeleteProgram(shaderProgramID);
    }
    catch (const std::exception& error) {
        std::cerr << "오류: " << error.what() << '\n';
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

bool make_model(const Base_models& bases, std::vector<Model>& models) {
    bool check;
    Model temp_model;
    if (add_on_models(bases, Model_Type::Cube, Draw_Type::Triangles, temp_model)) {
        init_local_model(models.back(),glm::vec3(0,0,0),glm::vec3(2,3,1),);
        init_world_model;
    }

    /*
    size_t model_num;
    const void* ebo_offset;             //맨 뒤에는 그룹의 마지막 인덱스를 저장해 크기를 구할때(그룹+1-그룹)으로 구하수 있게 함
    size_t vetex_size;                  //각 그룹당 정점 개수
    bool face_on;                       //면의 켜짐 꺼짐
    Draw_Type draw_type;                //그리기타입
    glm::vec3 local_pivot;              //모델좌표계 중심점
    glm::vec3 pivot_offset;             //월드좌표계중심점
    Transform_info transform;           //월드좌표계에서의 모델 변환
    glm::mat4 local_M{ 1.0f };
    glm::mat4 world_M{ 1.0f };

    model.model_num = base_num;
    model.ebo_offset = reinterpret_cast<const void*>(base.model_offset_list[base_num] * sizeof(unsigned int));
    model.draw_type = d_type;
    model.vetex_size = base.model_vertex_size[base_num];
    model.face_on = true;
    */
    return 0;
}
bool make_camera(std::vector<Camera>&cameras) {
    return 0;
}