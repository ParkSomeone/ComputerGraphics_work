#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm/glm.hpp>
#include <gl/glm/glm/gtc/matrix_transform.hpp>
#include <gl/glm/glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// OBJ 파일을 읽어 정점과 그룹별 삼각형 인덱스를 보관합니다.
// 각 그룹은 cube.obj에서 한 개의 사각형 면(+X/-X/+Y/-Y/+Z/-Z)입니다.
struct Model {
    std::vector<glm::vec3> vertices;
    std::vector<unsigned int> indices;
    std::vector<GLsizei> groupIndexCounts;
    std::vector<std::size_t> groupFirstIndices;
    std::vector<bool>grupe_rotate;
};

GLuint shaderProgram = 0;
GLuint vao = 0, vbo = 0, ebo = 0;

// OBJ 면 토큰 "정점/텍스처/법선"에서 정점 번호만 꺼냅니다.
// OBJ 번호는 1부터 시작하지만 C++ 벡터 인덱스는 0부터 시작합니다.
unsigned int parseVertexIndex(const std::string& token) {
    const std::size_t slash = token.find('/');
    const int objIndex = std::stoi(token.substr(0, slash));
    if (objIndex <= 0) throw std::runtime_error("cube.obj의 면 인덱스가 올바르지 않습니다.");
    return static_cast<unsigned int>(objIndex - 1);
}

// 정점과 면 그룹을 읽습니다. 각 f 행의 정점 수가 3보다 많으면
// 삼각형 부채꼴 방식으로 나누므로 다른 다각형 OBJ에도 재사용하기 쉽습니다.
bool loadObj(const std::string& filename, Model& model) {
    std::filesystem::path path(filename);
    if (!std::filesystem::exists(path))
        path = std::filesystem::path(__FILE__).parent_path() / filename;

    std::ifstream input(path);
    if (!input) {
        std::cerr << "OBJ 파일을 열 수 없습니다: " << path.string() << '\n';
        return false;
    }

    std::string line;
    bool groupHasFaces = false;
    std::size_t groupStart = 0;
    auto finishGroup = [&]() {
        if (groupHasFaces) {
            model.groupFirstIndices.push_back(groupStart);
            model.groupIndexCounts.push_back(static_cast<GLsizei>(model.indices.size() - groupStart));
            groupStart = model.indices.size();
            groupHasFaces = false;
        }
    };

    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "v") {
            glm::vec3 vertex;
            if (row >> vertex.x >> vertex.y >> vertex.z) model.vertices.push_back(vertex);
        } else if (kind == "g" || kind == "o") {
            // 새 그룹/오브젝트가 시작되면 이전 그룹의 인덱스 범위를 확정합니다.
            finishGroup();
        } else if (kind == "f") {
            std::vector<unsigned int> polygon;
            std::string token;
            while (row >> token) polygon.push_back(parseVertexIndex(token));
            if (polygon.size() < 3) continue;
            // 면을 삼각형으로 분해해 OpenGL의 GL_TRIANGLES 형식으로 저장합니다.
            for (std::size_t i = 1; i + 1 < polygon.size(); ++i) {
                model.indices.push_back(polygon[0]);
                model.indices.push_back(polygon[i]);
                model.indices.push_back(polygon[i + 1]);
            }
            groupHasFaces = true;
        }
    }
    finishGroup();
    return !model.vertices.empty() && !model.indices.empty();
}

std::string readTextFile(const std::string& filename) {
    std::filesystem::path path(filename);
    if (!std::filesystem::exists(path)) path = std::filesystem::path(__FILE__).parent_path() / filename;
    std::ifstream file(path);
    if (!file) throw std::runtime_error("셰이더 파일을 열 수 없습니다: " + path.string());
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

GLuint compileShader(GLenum type, const std::string& source) {
    GLuint shader = glCreateShader(type);
    const char* sourceText = source.c_str();
    glShaderSource(shader, 1, &sourceText, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(std::string("셰이더 컴파일 실패: ") + log);
    }
    return shader;
}

GLuint createShaderProgram() {
    GLuint vs = compileShader(GL_VERTEX_SHADER, readTextFile("vertex.glsl"));
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, readTextFile("fragment.glsl"));
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        glDeleteProgram(program);
        throw std::runtime_error(std::string("셰이더 링크 실패: ") + log);
    }
    return program;
}

void createBuffers(const Model& model) {
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, model.vertices.size() * sizeof(glm::vec3), model.vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, model.indices.size() * sizeof(unsigned int), model.indices.data(), GL_STATIC_DRAW);
}

// cube.obj의 그룹은 마주 보는 면 쌍으로 저장되어 있습니다:
// 0/1, 2/3, 4/5. 큐브 본체는 고정된 채 항상 여섯 면을 그립니다.
// 선택한 쌍에 속하는 정점에만 중심축 기준 회전 행렬을 적용합니다.
void drawScene(GLFWwindow* window, const Model& model, int pairIndex, float angle) {
    int width = 0, height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgram);

    // 회전 축은 선택된 마주 보는 면 쌍에 대응합니다.
    // 1: ±X 면 쌍을 Y축 중심으로, 2: ±Y 면 쌍을 Z축 중심으로,
    // 3: ±Z 면 쌍을 X축 중심으로 회전합니다. 나머지 네 면은 정지 상태입니다.
    glm::vec3 axis(0.0f);
    if (pairIndex == 0) axis.y = 1.0f;
    else if (pairIndex == 1) axis.z = 1.0f;
    else axis.x = 1.0f;

    const glm::mat4 view = glm::lookAt(glm::vec3(4.0f, 3.0f, 5.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    const glm::mat4 projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
    const glm::mat4 baseModel(1.0f); // 전체 큐브의 자세는 시간에 따라 바뀌지 않습니다.

    glBindVertexArray(vao);
    for (int side = 0; side < static_cast<int>(model.groupIndexCounts.size()); ++side) {
        glm::mat4 faceModel = baseModel;
        // 선택한 두 그룹만 움직입니다. 나머지 면에는 단위 행렬을 사용합니다.
        if (side == pairIndex * 2 || side == pairIndex * 2 + 1)
            faceModel = glm::rotate(baseModel, angle, axis);
        const glm::mat4 transform = projection * view * faceModel;
        const GLint location = glGetUniformLocation(shaderProgram, "transform");
        glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(transform));
        const void* offset = reinterpret_cast<const void*>(model.groupFirstIndices[side] * sizeof(unsigned int));
        glDrawElements(GL_TRIANGLES, model.groupIndexCounts[side], GL_UNSIGNED_INT, offset);
    }
}

// 키보드 조작: 1/2/3은 회전할 마주 보는 면 쌍(+X/-X, +Y/-Y, +Z/-Z),
// Space는 일시정지/재개, +/-는 회전 속도, ESC는 종료입니다.
// rotating은 숫자키 입력부터 360도 도달까지의 짧은 애니메이션 상태입니다.
struct Controls { int pairIndex = 0; bool rotating = false; float speed = 90.0f; float angle = 0.0f; double lastFrameTime = 0.0; };
void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    auto* controls = static_cast<Controls*>(glfwGetWindowUserPointer(window));
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    } else if (key >= GLFW_KEY_1 && key <= GLFW_KEY_3) {
        // 숫자를 누른 순간 선택 쌍을 정하고 0도에서 출발합니다.
        // 회전 중 다시 누르면 새 선택 면이 새 1회 회전을 시작합니다.
        controls->pairIndex = key - GLFW_KEY_1;
        controls->angle = 0.0f;
        controls->rotating = true;
    }
}

int main() {
    Model model;
    if (!loadObj("cube.obj", model)) {
        std::cerr << "cube.obj에 읽을 수 있는 정점/면 데이터가 없습니다.\n";
        return 1;
    }
    if (model.groupIndexCounts.size() < 6) {
        std::cerr << "cube.obj에 6개 면 그룹이 필요합니다.\n";
        return 1;
    }
    if (!glfwInit()) { std::cerr << "GLFW 초기화 실패\n"; return 1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(900, 700, "Opposite Cube Faces - 002", nullptr, nullptr);
    if (!window) { glfwTerminate(); std::cerr << "창 생성 실패\n"; return 1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window); glfwTerminate(); std::cerr << "GLEW 초기화 실패\n"; return 1;
    }
    while (glGetError() != GL_NO_ERROR) {} // GLEW 초기화에서 발생할 수 있는 선행 OpenGL 오류를 비웁니다.

    Controls controls;
    glfwSetWindowUserPointer(window, &controls);
    glfwSetKeyCallback(window, keyCallback);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
    try {
        shaderProgram = createShaderProgram();
        createBuffers(model);
        controls.lastFrameTime = glfwGetTime();
        while (!glfwWindowShouldClose(window)) {
            const double now = glfwGetTime();
            const float deltaSeconds = static_cast<float>(now - controls.lastFrameTime);
            controls.lastFrameTime = now;
            if (controls.rotating) {
                controls.angle += glm::radians(controls.speed) * deltaSeconds;
                // 360도에 도달하면 정확히 한 바퀴에서 멈추고 추가 회전을 하지 않습니다.
                if (controls.angle >= 6.28318530718f) {
                    controls.angle = 0.0f;
                    controls.rotating = false;
                }
            }
            drawScene(window, model, controls.pairIndex, controls.angle);
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
        glDeleteBuffers(1, &ebo); glDeleteBuffers(1, &vbo); glDeleteVertexArrays(1, &vao);
        glDeleteProgram(shaderProgram);
    } catch (const std::exception& error) {
        std::cerr << "오류: " << error.what() << '\n';
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

