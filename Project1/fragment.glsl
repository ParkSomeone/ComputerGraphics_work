#version 330 core

// 버텍스 셰이더가 보간한 색을 받아 화면 픽셀 색으로 출력합니다.
in vec3 passColor;
out vec4 FragColor;

void main()
{
    FragColor = vec4(passColor, 1.0);
}