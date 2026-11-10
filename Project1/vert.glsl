#version 330 core

// PDF OBJ 예제에서 읽은 Vertex의 위치를 main.cpp가 속성 0으로 전달합니다.
layout (location = 0) in vec3 vPos;
// CPU가 모델/뷰/투영 행렬을 P * V * M으로 합쳐 전달합니다.
uniform mat4 transform;
out vec3 passColor;

void main()
{
    // PDF 좌표계 변환 예제처럼 동차 좌표에 합성 행렬을 적용합니다.
    gl_Position = transform * vec4(vPos, 1.0);
    // 텍스처/조명은 목표에 필요하지 않아 사용하지 않고, 정점 위치로 면 색을 구분합니다.
    passColor = 0.35 + 0.65 * vPos;
}