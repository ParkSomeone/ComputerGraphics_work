/*
camera_active_list관리

list는 vector로 관리
list는 aspec, fov, 

draw_sence에서 list받고 돌면서 순환

list의 삭제는 active_list.capacity() - active_list.size() >= N 로 
빈 원소고간이 5개 이상이면 shrink_to_fit()로 메모리 최적화
main의 camera_active_list에 Active_Camera_Info뽑아서
(win_size 의 너비: W, win_size의 높이: H)
Active_Camera_Info내의 변수(x,y,w,h)
glViewport(x*W, y*H, w*W, h*H)
aspect는 W,H로 결정
*/
/*
eye랑 at 모두 attach형식이라면?
*/