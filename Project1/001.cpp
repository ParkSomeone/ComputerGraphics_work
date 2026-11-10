// PDF 마지막 페이지의 OBJ 읽기 예제 구조(Vertex, Face, Model, read_obj_file)를 사용합니다.
// GLFW 창에서 OBJ 메시를 읽고 PDF의 좌표계 변환 행렬로 출력합니다.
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

// OBJ의 v 레코드: PDF 예제처럼 정점의 x, y, z만 저장합니다.
typedef struct {
    float x, y, z;
} Vertex;

// OBJ의 f 레코드: PDF 예제처럼 삼각형을 구성하는 세 정점 인덱스를 저장합니다.
typedef struct {
    unsigned int v1, v2, v3;
} Face;

// PDF 예제의 모델 컨테이너: 정점 배열/개수와 면 배열/개수를 함께 관리합니다.
typedef struct {
    Vertex* vertices;
    size_t vertex_count;
    Face* tri_index;
    size_t face_count;
} Model;

GLuint shaderProgramID = 0;
GLuint VAO = 0, VBO_position = 0, EBO_index = 0;

// 키 1~6으로 각 방향 면의 표시 여부를 전환합니다.
std::array<bool, 6> faceVisible = { true, true, true, true, true, true };
// 각 면의 인덱스 구간을 저장해 키 입력 후 해당 면만 그립니다.
std::array<GLsizei, 6> sideIndexCount = {};
std::array<size_t, 6> sideIndexByteOffset = {};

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
bool read_obj_file(const char* filename, Model* model) {
    model->vertices = nullptr;
    model->tri_index = nullptr;
    model->vertex_count = 0;
    model->face_count = 0;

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

    char line[MAX_LINE_LENGTH];
    while (std::fgets(line, sizeof(line), file)) {
        read_newline(line);
        if (line[0] == 'v' && line[1] == ' ') model->vertex_count++;
        else if (line[0] == 'f' && line[1] == ' ') model->face_count++;
        // vt/vn/재질/그룹 데이터는 이 큐브 위치 출력에 불필요해 세지 않습니다.
    }

    if (model->vertex_count == 0 || model->face_count == 0) {
        std::fclose(file);
        std::cerr << "OBJ에 정점 또는 면이 없습니다.\n";
        return false;
    }
    model->vertices = static_cast<Vertex*>(std::malloc(model->vertex_count * sizeof(Vertex)));
    model->tri_index = static_cast<Face*>(std::malloc(model->face_count * sizeof(Face)));
    if (!model->vertices || !model->tri_index) {
        std::free(model->vertices);
        std::free(model->tri_index);
        model->vertices = nullptr;
        model->tri_index = nullptr;
        std::fclose(file);
        std::cerr << "OBJ 메모리 할당 실패\n";
        return false;
    }

    std::rewind(file);          //파일의 읽던부분을 다시 첫부분으로 
    size_t vertex_index = 0;    //정점 인덱스 초기화
    size_t face_index = 0;      //폴리곤 인덱스 초기화
    while (std::fgets(line, sizeof(line), file)) {
        read_newline(line);
        if (line[0] == 'v' && line[1] == ' ') {
            // PDF 예제와 같이 v 뒤의 세 실수 좌표를 정점 배열에 저장합니다.
            if (vertex_index < model->vertex_count &&
                sscanf_s(line + 2, "%f %f %f",
                    &model->vertices[vertex_index].x,
                    &model->vertices[vertex_index].y,
                    &model->vertices[vertex_index].z) == 3) {           //xyz값 입력후 인덱스 증가
                vertex_index++;
            }
        } else if (line[0] == 'f' && line[1] == ' ') {
            // PDF 예제의 세 면 인덱스 읽기를 보완해 v//vn 표기의 앞 숫자를 읽습니다.
            char t1[64] = {}, t2[64] = {}, t3[64] = {};
            if (face_index < model->face_count &&
                sscanf_s(line + 2, "%63s %63s %63s",
                    t1, static_cast<unsigned>(_countof(t1)),
                    t2, static_cast<unsigned>(_countof(t2)),
                    t3, static_cast<unsigned>(_countof(t3))) == 3) {
                model->tri_index[face_index].v1 = read_position_index(t1);
                model->tri_index[face_index].v2 = read_position_index(t2);
                model->tri_index[face_index].v3 = read_position_index(t3);
                face_index++;
            }
        }
    }
    std::fclose(file);
    if (vertex_index != model->vertex_count || face_index != model->face_count) {
        std::cerr << "OBJ 정점/면 데이터 해석에 실패했습니다.\n";
        std::free(model->vertices);
        std::free(model->tri_index);
        model->vertices = nullptr;
        model->tri_index = nullptr;
        return false;
    }
    return true;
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

// 정점 좌표와 면의 평면을 이용해 각 삼각형이 속한 큐브 면(6방향)을 판별합니다.
int classifyFace(const Model& model, const Face& face,
                 const Vertex& minV, const Vertex& maxV) {
    const Vertex& a = model.vertices[face.v1];
    const Vertex& b = model.vertices[face.v2];
    const Vertex& c = model.vertices[face.v3];
    const float eps = 1.0e-5f;
    auto onPlane = [eps](float x, float y, float z, float plane) {
        return std::fabs(x - plane) < eps && std::fabs(y - plane) < eps && std::fabs(z - plane) < eps;
    };
    if (onPlane(a.x, b.x, c.x, maxV.x)) return 0; // +X
    if (onPlane(a.x, b.x, c.x, minV.x)) return 1; // -X
    if (onPlane(a.y, b.y, c.y, maxV.y)) return 2; // +Y
    if (onPlane(a.y, b.y, c.y, minV.y)) return 3; // -Y
    if (onPlane(a.z, b.z, c.z, maxV.z)) return 4; // +Z
    if (onPlane(a.z, b.z, c.z, minV.z)) return 5; // -Z
    return -1; // 큐브의 여섯 평면에 놓이지 않은 면은 이 키 토글 대상이 아닙니다.
}

// Model의 정점/면 배열로 VAO, 정점 버퍼, 면별 인덱스 버퍼를 만듭니다.
void InitBuffer(const Model& model) {
    Vertex minV = model.vertices[0];
    Vertex maxV = model.vertices[0];
    for (size_t i = 1; i < model.vertex_count; ++i) {
        const Vertex& v = model.vertices[i];
        minV.x = std::min(minV.x, v.x); minV.y = std::min(minV.y, v.y); minV.z = std::min(minV.z, v.z);
        maxV.x = std::max(maxV.x, v.x); maxV.y = std::max(maxV.y, v.y); maxV.z = std::max(maxV.z, v.z);
    }

    // EBO 안에 +X, -X, +Y, -Y, +Z, -Z 순으로 인덱스를 묶어 저장합니다.
    std::array<std::vector<unsigned int>, 6> sideIndices;
    for (size_t i = 0; i < model.face_count; ++i) {
        const Face& face = model.tri_index[i];
        const int side = classifyFace(model, face, minV, maxV);
        if (side >= 0) {
            sideIndices[side].push_back(face.v1);
            sideIndices[side].push_back(face.v2);
            sideIndices[side].push_back(face.v3);
        }
    }
    std::vector<unsigned int> allIndices;
    for (size_t side = 0; side < sideIndices.size(); ++side) {
        sideIndexByteOffset[side] = allIndices.size() * sizeof(unsigned int);
        sideIndexCount[side] = static_cast<GLsizei>(sideIndices[side].size());
        allIndices.insert(allIndices.end(), sideIndices[side].begin(), sideIndices[side].end());
    }
    for (int i = 0; i < allIndices.size(); i++) {
        std::cout << allIndices[i] << std::endl; i++;
    }
    glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);
    glGenBuffers(1, &VBO_position);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_position);
    glBufferData(GL_ARRAY_BUFFER, model.vertex_count * sizeof(Vertex), model.vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &EBO_index);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO_index);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, allIndices.size() * sizeof(unsigned int), allIndices.data(), GL_STATIC_DRAW);
}
// PDF의 M, V, P 좌표계 변환을 합성해 셰이더에 전달하고 켜진 면만 그립니다.
void drawScene(int width, int height) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);

    //모델 변환
    glm::mat4 M(1.0f);
    M = glm::rotate(M, static_cast<float>(glfwGetTime()) * glm::radians(35.0f), glm::vec3(0.5f, 1.0f, 0.2f));
    M = glm::translate(M, glm::vec3(-0.5f, -0.5f, -0.5f));
    //카메라 위치와 바라보는 방향
    const glm::mat4 V = glm::lookAt(glm::vec3(2.2f, 1.8f, 2.6f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    //투영변환
    const glm::mat4 P = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
    const glm::mat4 transform = P * V * M;

    // PDF 예제의 uniform 행렬 전달 방식(glUniformMatrix4fv)을 사용합니다.
    const GLint transformLoc = glGetUniformLocation(shaderProgramID, "transform");
    glUniformMatrix4fv(transformLoc, 1, GL_FALSE, glm::value_ptr(transform));
    glBindVertexArray(VAO);
    for (size_t side = 0; side < faceVisible.size(); ++side) {
        if (faceVisible[side] && sideIndexCount[side] > 0) {
            const void* offset = reinterpret_cast<const void*>(sideIndexByteOffset[side]);
            glDrawElements(GL_TRIANGLES, sideIndexCount[side], GL_UNSIGNED_INT, offset);
        }
    }
}

// 숫자키 1~6은 +X, -X, +Y, -Y, +Z, -Z 면을 각각 토글합니다.
void key_callback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return; // 키를 누르고 있는 동안 반복 전환되지 않도록 최초 누름만 처리합니다.
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        return;
    }
    if (key >= GLFW_KEY_1 && key <= GLFW_KEY_6) {
        const size_t side = static_cast<size_t>(key - GLFW_KEY_1);
        faceVisible[side] = !faceVisible[side];
        const char* names[6] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
        std::cout << "키 " << (side + 1) << " / " << names[side] << " 면: "
                  << (faceVisible[side] ? "표시" : "숨김") << '\n';
    }
}
int main() {
    Model model{};
    if (!read_obj_file("cube.obj", &model)) return 1;

    if (!glfwInit()) {
        std::cerr << "GLFW 초기화 실패\n";
        std::free(model.vertices);
        std::free(model.tri_index);
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(800, 600, "cube.obj", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        std::free(model.vertices);
        std::free(model.tri_index);
        std::cerr << "OpenGL 창 생성 실패\n";
        return 1;
    }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window);
        glfwTerminate();
        std::free(model.vertices);
        std::free(model.tri_index);
        std::cerr << "GLEW 초기화 실패\n";
        return 1;
    }
    while (glGetError() != GL_NO_ERROR) {} // GLEW 초기화로 남은 오류만 정리합니다.

    try {
        glEnable(GL_DEPTH_TEST); // PDF 설명의 깊이 검사: 가까운 면이 뒤쪽 면보다 앞에 보이게 합니다.
        glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
        glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int w, int h) { glViewport(0, 0, w, h); });
        glfwSetKeyCallback(window, key_callback);
        shaderProgramID = make_shaderProgram();
        InitBuffer(model);
        while (!glfwWindowShouldClose(window)) {
            int width = 0, height = 0;
            glfwGetFramebufferSize(window, &width, &height);
            drawScene(width, height);
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
        glDeleteBuffers(1, &EBO_index);
        glDeleteBuffers(1, &VBO_position);
        glDeleteVertexArrays(1, &VAO);
        glDeleteProgram(shaderProgramID);
    } catch (const std::exception& error) {
        std::cerr << "오류: " << error.what() << '\n';
        glfwDestroyWindow(window);
        glfwTerminate();
        std::free(model.vertices);
        std::free(model.tri_index);
        return 1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    std::free(model.vertices);
    std::free(model.tri_index);
    return 0;
}