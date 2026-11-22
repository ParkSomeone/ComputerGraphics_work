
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
#include <optional>//포인터의 NULL값(nullptr) 뿐만아니라 다른 변수의 NULL값도 가능하도록 하는 라이브러리
#include<unordered_map>//모델을 id값 기반으로 검색할수 있는 라이브러리
#include<limits>//변수값이 최대로 도달했는지 확인하기 위한 라이브러리
#include<utility>//std::move 사용 목적

#define MAX_LINE_LENGTH 512
using Model_Member_Id = std::uint64_t;
using Model_Group_Id = std::uint32_t;
using Camera_Id = std::uint64_t;

enum class Draw_Type { Points, Triangles, Lines };
enum class Model_Type { Axis, Cube };
enum class Camera_Type { Ortho, Perspective };
enum class MoveMode { Relative, Absolute };//model_set_world_position()에 사용됨 Relative:이동량, Absolute: 절대좌표
enum class ModelCategory { player, object };//모델 그룹의 카테고리

// OBJ의 f 레코드: PDF 예제처럼 삼각형을 구성하는 세 정점 "인덱스"를 저장합니다.
struct Tri {
	unsigned int v1, v2, v3;
};

struct Line {
	unsigned int v1, v2;
};

struct Model_transform {
	glm::vec3 translate{ 0.0f };
	glm::vec3 rotation{ 0.0f };
	glm::vec3 scale{ 1.0f };
};
struct Model_local {
	glm::vec3 local_axis;
	glm::vec3 world_axis;
	glm::vec3 size;
};

struct Base_model {//base_models의 멤버로 추가할 예정
	unsigned int  model_offset_list;     //base별 model의 시작지점 저장
	size_t model_ebo_size;
	Model_Type model_type;
	glm::vec3 min;
	glm::vec3 max;
};

struct Base_models {
	std::vector<Base_model> base_info;

	std::vector <glm::vec3> vbo_buffer;                  //vbobuffer
	std::vector<unsigned int> ebo_buffer;                //삼각형을 구성하는 세 정점 "인덱스"를 저장(veo인계 후 비우기)
};

using Model_GroupId = std::uint64_t;
using Model_Member = std::uint32_t;

//모델 레퍼런스
struct Model_Ref {
	Model_GroupId group_id;
	Model_Member model_id;
};

struct Model {
	Model_Member model_id = 0;
	Model_Type model_type{};
	Draw_Type draw_type{};

	std::optional<Model_Member> parent_id;
	std::vector<Model_Member> child_ids;

	glm::vec3 world_pivot{ 0.0f };
	glm::vec3 pivot_offset{ 0.0f };
	Model_transform transform{};

	glm::mat4 local_M{ 1.0f };
	glm::mat4 world_M{ 1.0f };
	glm::mat4 world_pose_M{ 1.0f }; // 계층에 전달하는 변환: transform은 포함하고 local_M 형상 크기는 제외
	size_t ebo_size = 0;
	const void* ebo_offset = nullptr;
	bool is_on = true;
	bool world_M_dirty = true;
};
//모델 생성시 초기화 할때 사용하는 값
struct ModelCreateInfo {
	Model_Type model_type;
	Draw_Type draw_type;
	ModelCategory root_category; // 부모가 없을 때 새 그룹의 분류

	glm::vec3 local_axis;
	glm::vec3 world_axis;
	glm::vec3 size;
	glm::vec3 parent_anchor_pos;
};
struct ModelGroup {
	ModelCategory category;
	std::unordered_map<Model_Member, Model> members;
	std::vector<Model_Member> creation_order;		//members의 순회순서를 지정하기 위해 멤버모델 id값의 vector저장(추가,삭제시 갱신 필요)
	Model_Member next_member_id = 1; // 0은 루트 모델(ModelStore의 create_model에서 0을 수여받고, 그 이후에 여기를 참조하므로 기본값은 1)
};


struct Camera_transform {
	glm::vec3 translate{ 0.0f };
	glm::vec3 rotation{ 0.0f };
};
struct Camera_pose {
	glm::vec3 eye;
	glm::vec3 at;
	glm::vec3 up;
};
struct Camera_projection {
	float fov;
	float near;
	float far;
};
struct Camera_viewport {
	GLint x;            //출력시작값
	GLint y;
	GLsizei width;      //출력너비,폭
	GLsizei height;
};
struct Camera {
	Model* parent;  //카메라가 위치할 부모모델
	glm::vec3 pivot;//부모모델의 어디에 위치할지(부모가 없으면 카메라의 초기 위치값)

	Camera_transform transform;//카메라의변환행렬
	//aspect은 camera.viewport에서 구함
	bool is_on;
	Camera_Type type;
	Camera_pose pose;
	Camera_projection projection;
	Camera_viewport viewport;
};

class ModelStore {
private:
	std::unordered_map<Model_GroupId, ModelGroup> groups_;
	Model_GroupId next_group_id_ = 1;
	std::vector<Model_Ref>dirty_model_list;

	void init_world_model(Model& model, std::optional<Model_Member> parent_id, const glm::vec3& parent_anchor_pos) {
		model.parent_id = parent_id;

		// parent_anchor_pos와 child_pivot_in_parent는 부모 로컬 좌표계(루트면 월드 좌표계) 값이다.
		const glm::mat4 pose = make_pose(model);
		const glm::vec3 child_pivot_in_parent = glm::vec3(pose * glm::vec4(model.world_pivot, 1.0f));
		model.pivot_offset = parent_anchor_pos - child_pivot_in_parent;
		model.world_M_dirty = true;
	}

	void set_world_M(Model_Ref ref) {//AI생성
		Model* model = find_model(ref);
		if (model == nullptr) return;

		const glm::mat4 pose = make_pose(*model);
		const glm::mat4 offset_M = glm::translate(glm::mat4(1.0f), model->pivot_offset);
		const glm::mat4 child_pose_in_parent = offset_M * pose;

		if (model->parent_id.has_value()) {
			const Model_Ref parent_ref{ ref.group_id, *model->parent_id };
			Model* parent = find_model(parent_ref);
			if (parent == nullptr) {
				std::cerr << "ModelStore::set_world_M() cannot find parent model" << std::endl;
				return;
			}
			model->world_pose_M = parent->world_pose_M * child_pose_in_parent;
		}
		else {
			model->world_pose_M = child_pose_in_parent;
		}

		model->world_M = model->world_pose_M * model->local_M;
		model->world_M_dirty = false;
	}

	void mark_subtree_dirty(Model_Ref ref) {//AI생성(모델의 갱신이 필요할때 자식도 갱신돌리는 함수)
		Model* model = find_model(ref);
		if (model == nullptr) return;

		model->world_M_dirty = true;
		for (Model_Member child_id : model->child_ids) {
			mark_subtree_dirty(Model_Ref{ ref.group_id, child_id });
		}
	}

public:
	std::optional<Model_Ref> create_model(const Base_models& bases, const ModelCreateInfo& info, std::optional<Model_Ref> parent = std::nullopt) {
		Model model{};	//초기활할 값을 담을 임시model 선언

		if (!load_model(bases, info.model_type, info.draw_type, model)) {
			return std::nullopt;
		}

		//id값 초기화
		Model_GroupId group_id;
		Model_Member member_id;

		if (parent.has_value()) {//부모정보가 nullop가 아니면
			// 자식은 부모와 같은 그룹에 들어감
			auto group_it = groups_.find(parent->group_id);//인자값인 unordered_map<ModelGroupId, ModelGroup>를 찾아서 group_it에 대입
			if (group_it == groups_.end()) return std::nullopt;//인자값이 실제 group_id인지 확인하고 없으면 return

			auto parent_it = group_it->second.members.find(parent->model_id);	//찾은 group_id의 .second(value,ModelGroup타입)의 멤버모델을 담은 unorderd컨테이너 members내에서 함수의 입력인자인parent의 id값 검색(그룹내의 id값)
			if (parent_it == group_it->second.members.end()) {
				return std::nullopt;
			}

			group_id = parent->group_id;
			member_id = group_it->second.next_member_id++;//찾은 그룹에서 관리하는 id값 수여후 1증가
			model.parent_id = parent->model_id;//부모 동기화
		}
		else {
			// 최상위 모델은 새 그룹의 0번 멤버
			group_id = next_group_id_++;	//그룹id값 수여후 1증가
			member_id = 0;					//모델 id값은 0
			model.parent_id = std::nullopt;	//부모 없음

			ModelGroup new_group{};			//새 그룹 생성
			new_group.category = info.root_category;	//카테고리 초기화(사용안할예정)
			groups_.emplace(group_id, std::move(new_group));	//생성한 그룹 추가
		}

		model.model_id = member_id;
		//id 초기화 완료

		//모델 삽입
		ModelGroup& group = groups_.at(group_id);	//key인 gruop_id에 위치한 value(그룹정보)을 복사한 임시그룹생성
		auto [model_it, inserted] = group.members.emplace(member_id, std::move(model));	//그룹에 id값과 모델 정보를 삽입 후 model_it에 저장후 inserted에 성공여부 저장
		//emplace의 반환값은 std::pair로, 반복자, 삽입성공여부가 들어가있다.
		if (!inserted) return std::nullopt;

		group.creation_order.push_back(member_id);//순회순서 갱신

		// 요청한 초기화 순서
		init_local_model(model_it->second, info.local_axis, info.world_axis, info.size);

		init_world_model(model_it->second, model_it->second.parent_id, info.parent_anchor_pos);

		if (parent.has_value()) {
			group.members.at(parent->model_id).child_ids.push_back(member_id);
		}

		set_world_M(Model_Ref{ group_id, member_id });
		return Model_Ref{ group_id, member_id };
	}

	Model* find_model(Model_Ref ref) {
		auto group_iter = groups_.find(ref.group_id);
		if (group_iter == groups_.end()) {
			std::cerr << "ModelStore<<find_model() cannot found group";
			return nullptr;
		}
		auto model_iter = group_iter->second.members.find(ref.model_id);
		if (model_iter == group_iter->second.members.end()) {
			std::cerr << "ModelStore<<find_model() cannot found model";
			return nullptr;
		}
		return &model_iter->second;
	}

	void model_set_translate(Model_Ref ref, MoveMode transe_type,glm::vec3 moveVector) {
		auto model = find_model(ref);
		if (model == nullptr) {
			std::cerr << "model_set_translate<<find_model() cannot found model";
			return;
		}
		if (transe_type == MoveMode::Relative) { model->transform.translate += moveVector; }
		else { model->transform.translate = moveVector; }
	}
	void move(Model_Ref ref, glm::bvec3 rotate_axis, glm::vec3 rotate_offset, float speed) {//AI생성
		auto model = find_model(ref);
		if (model == nullptr) return;
		// glm::bvec3 rotate_axis 회전 적용할 모델rotate
		// glm::vec3 rotate_offset model의 기준으로 어느방향으로 이동할지(model의 rotate값 그대로 적용:0.0f ,0.0f, 0.0f)
		glm::vec3 base_rotate;
		base_rotate.x = (rotate_axis.x ? model->transform.rotation.x : 0.0f);
		base_rotate.y = (rotate_axis.y ? model->transform.rotation.y : 0.0f);
		base_rotate.z = (rotate_axis.z ? model->transform.rotation.z : 0.0f);
		const glm::vec3 angles = glm::radians(base_rotate + rotate_offset);        //모델이 바라보는 방향과 모델을 기준으로 이동할 방향을 합친다
		glm::mat4 rotate_dir(1.0f);
		rotate_dir = glm::rotate(rotate_dir, angles.x, glm::vec3(1, 0, 0));                     //x축을 기준으로하는 최종이동방향을 구한다
		rotate_dir = glm::rotate(rotate_dir, angles.y, glm::vec3(0, 1, 0));                     //y축을 기준으로하는 최종이동방향을 구한다
		rotate_dir = glm::rotate(rotate_dir, angles.z, glm::vec3(0, 0, 1));                     //z 축을 기준으로하는 최종이동방향을 구한다

		const glm::vec3 local_forward(0.0f, 0.0f, -1.0f);     //rotate가 0,0,0이면 z축의 음의 방향으로 이동(정면: -z)
		//필요시 model의 멤버변수로 입력할 예정
		glm::vec3 move_dir = glm::normalize(glm::vec3((rotate_dir)*glm::vec4(local_forward, 0.0f)));
		model->transform.translate += move_dir * speed;
		mark_subtree_dirty(ref);
	}
	void rotate(Model_Ref ref, const glm::vec3& delta_rotate) {
		auto model = find_model(ref);
		if (model == nullptr) return;
		model->transform.rotation += delta_rotate;
		mark_subtree_dirty(ref);
	}
	void resize(Model_Ref ref, const glm::vec3& delta_size) {
		auto model = find_model(ref);
		if (model == nullptr) return;
		model->transform.scale += delta_size;
		mark_subtree_dirty(ref);
	}

	glm::mat4 make_pose(Model& model){
		glm::mat4 pose(1.0f);

		// 이 이동값은 부모 로컬 좌표계의 이동으로 해석합니다.
		pose = glm::translate(pose, model.transform.translate);
		pose = glm::translate(pose, model.world_pivot);

		pose = glm::rotate(pose, glm::radians(model.transform.rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
		pose = glm::rotate(pose, glm::radians(model.transform.rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
		pose = glm::rotate(pose, glm::radians(model.transform.rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));

		pose = glm::scale(pose, model.transform.scale);
		pose = glm::translate(pose, -model.world_pivot);

		return pose;
	}

	glm::mat4 retrun_M(Model_Ref ref) {
		update_dirty_world_matrices(ref);
		auto model = find_model(ref);
		if (model == nullptr) {
			std::cerr << "return_M, cannot found model_ref";
			return;
		}

		return model->world_M;
	}

	void update_dirty_world_matrices(std::optional<Model_Ref> update_ref) {
		// creation_order는 부모가 자식보다 먼저 생성된다는 전제에서 부모-자식 순서를 보장한다.

		if (update_ref.has_value()) {
			auto model_ptr = find_model(*update_ref);		//갱신할 모델의 포인터 생성
			if (model_ptr == nullptr) return;
			if (model_ptr->world_M_dirty==false) { return; }		//모델의 갱신여부가 false면 리턴
			if (model_ptr->parent_id) {		//갱신할 모델이 부모가 있으면
				update_dirty_world_matrices(Model_Ref{ update_ref->group_id,*model_ptr->parent_id });	//부모모델의 갱신 함수 호출
			}
			set_world_M(*update_ref);						//갱신
			return;
		}


		std::vector<Model_Ref>pending;
		pending.swap(dirty_model_list);
		for (const Model_Ref& ref : pending) {
			update_dirty_world_matrices(ref);
		}
	}


};


class CameraStore {
private:
	std::unordered_map<Camera_Id, Camera> cameras_;
	Camera_Id next_camera_id_ = 1;
	std::optional<Camera_Id> active_camera_id_;

public:
	std::optional<Camera_Id> create_camera(Camera camera) {
		const Camera_Id id = next_camera_id_++;

		auto [it, inserted] =
			cameras_.emplace(id, std::move(camera));

		if (!inserted) {
			return std::nullopt;
		}

		return id;
	}

	Camera* find_camera(Camera_Id id) {
		auto it = cameras_.find(id);
		if (it == cameras_.end()) {
			return nullptr;
		}

		return &it->second;
	}

	const Camera* find_camera(Camera_Id id) const {
		auto it = cameras_.find(id);
		if (it == cameras_.end()) {
			return nullptr;
		}

		return &it->second;
	}

	bool set_active_camera(Camera_Id id) {
		if (cameras_.find(id) == cameras_.end()) {
			return false;
		}

		active_camera_id_ = id;
		return true;
	}

	Camera* get_active_camera() {
		if (!active_camera_id_) {
			return nullptr;
		}

		return find_camera(*active_camera_id_);
	}

	const Camera* get_active_camera() const {
		if (!active_camera_id_) {
			return nullptr;
		}

		return find_camera(*active_camera_id_);
	}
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
bool read_obj_file(const char* filename, Base_models& models, Model_Type type) {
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

	Base_model base;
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

	if (models.vbo_buffer.size() == vector_offset || models.ebo_buffer.size() == befor_ebo_size) {
		std::fclose(file);
		std::cerr << "OBJ에 정점 또는 면이 없습니다.\n";
		return false;
	}

	base.model_offset_list = befor_ebo_size;              //base model의 ebo offset
	base.model_ebo_size = models.ebo_buffer.size() - befor_ebo_size;
	base.max = max_pos;
	base.min = min_pos;
	base.model_type = type;

	models.base_info.push_back(base);

	return true;
}

bool set_camera_eye(Model* parent) {
	return 1;
}
bool init_camera_pose(Camera camera, const glm::vec3 eye, const glm::vec3 at, const glm::vec3 up) {
	camera.pose.eye = eye;
	camera.pose.at = at;
	camera.pose.up = up;
	return 1;
}
bool init_camera_projection(Camera camera, const float fov, const float near, const float far) {
	camera.projection.fov = fov;
	camera.projection.near = near;
	camera.projection.far = far;
	return 1;
}
bool init_camera_viewport(Camera camera, const GLint x, const GLint y, const GLsizei width, const GLsizei height) {
	camera.viewport.x = x;
	camera.viewport.y = y;
	camera.viewport.width = width;
	camera.viewport.height = height;
	return 1;
}


bool load_model(const Base_models& bases, const Model_Type m_type, const Draw_Type d_type, Model& model) {
	for (const Base_model& base : bases.base_info) {
		if (base.model_type == m_type) {
			model.model_type = m_type;
			model.ebo_offset = reinterpret_cast<const void*>(base.model_offset_list * sizeof(unsigned int));
			model.draw_type = d_type;
			model.ebo_size = base.model_ebo_size;
			model.is_on = true;
			return true;
		}
	}

	std::cerr << "not found model_type" << std::endl;
	return false;
}

void init_local_model(Model& model, glm::vec3 local_axis, glm::vec3 world_axis, glm::vec3 size) {       //axis: 모델의 기준점을 0,0으로 위치하기 위한 변수 pos:모델의 월드좌표계에서 위치한 기준점
	//M=T((−axis*size)+pos)⋅S(size) 월드좌표계초기화
	glm::vec3 local_pivot = (-local_axis * size);     //local단계에서의 변환에 사용되는 기준점

	glm::mat4 local_M(1.0f);                            //로컬좌표계 내에서 초기 변환
	model.local_M = glm::translate(model.local_M, local_pivot);
	model.local_M = glm::scale(model.local_M, size);
	model.world_pivot = glm::vec3(model.local_M * glm::vec4(world_axis, 1.0f));		//변환전에 잡은 world_axis를 변환행렬에 맞춰 보정
}