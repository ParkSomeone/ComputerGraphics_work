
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
using Model_GroupId = std::uint64_t;
using Model_Member = std::uint32_t;
using Camera_Id = std::uint64_t;

enum class Draw_Type { Points, Triangles, Lines };
enum class Model_Type { Axis, Cube };
enum class MoveMode { Relative, Absolute };//model_set_world_position()에 사용됨 Relative:이동량, Absolute: 절대좌표
enum class ModelCategory { player, object };//모델 그룹의 카테고리
enum class Camera_Projection_Type { Ortho, Perspective };//직교투영, 원근투영
enum class Camera_Attachment_Type { Eye, At };//모델이 eye기준인지 at기준인지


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
	glm::quat world_R{ 1.0,0.0f,0.0f,0.0f };	//size값과 별개의 world좌표계에서의 회전값 저장용(카메라에 적용할것)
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
	glm::vec3 translate{ 0.0f };//attachment_type의 값에 적용함
	glm::vec3 rotation{ 0.0f };//attachment_type가 아닌값에 적용함
};
struct Camera_Parent_Attachment {
	Model_Ref parent_model_ref;	//카메라의 위치에 영향을 받을 부모모델
	glm::vec3 pivot;		//부모모델의 좌표계에서 어디에 위치할지
	glm::vec3 anchor_world;	//Camera_transform.translate에 더할 최종값
};
struct Camera_pose {
	glm::vec3 eye;	//부모가 있으면 world axis역할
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
	//aspect은 camera.viewport에서 구함
	//Camera_pose는 parent_attachment_info와 look_distance를 통해 계산해서 받음
	std::optional<Camera_Parent_Attachment>parent_attachment_info;//카메라의 부모 모델
	float look_distance;//eye와 at의 거리
	Camera_Attachment_Type attach_type;
	Camera_Projection_Type projecion_type;
	Camera_projection projection;

	Camera_transform transform;//카메라의변환행렬
};
struct Camera_Create_Info{
	Camera_Projection_Type projection_type{ Camera_Projection_Type::Perspective };
	Camera_Attachment_Type attachment_type;
	float look_distance{ 1.0f };//eye와 at의 거리

	float fov{ 100.0f };
	float near{ 0.0f };;
	float far{ 100.0f };

	//Camera_viewport정보는 Active_Camera_List에 저장
};
struct Active_Camera_List {
	Model_GroupId camera_id;
	Camera_viewport viewport;
};
class ModelStore {
private:
	std::unordered_map<Model_GroupId, ModelGroup> groups_;
	Model_GroupId next_group_id_ = 1;
	std::vector<Model_Ref>dirty_model_list;

	bool load_model(const Base_models& bases, Model_Type m_type, Draw_Type d_type, Model& model) const {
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

	void init_local_model(Model& model, const glm::vec3& local_axis,
		const glm::vec3& world_axis, const glm::vec3& size) const {
		const glm::vec3 local_pivot = -local_axis * size;

		model.local_M = glm::mat4(1.0f);
		model.local_M = glm::translate(model.local_M, local_pivot);
		model.local_M = glm::scale(model.local_M, size);
		model.world_pivot = glm::vec3(model.local_M * glm::vec4(world_axis, 1.0f));
	}
	void init_world_model(Model& model, std::optional<Model_Member> parent_id, const glm::vec3& parent_anchor_pos) {
		model.parent_id = parent_id;

		// parent_anchor_pos와 child_pivot_in_parent는 부모 로컬 좌표계(루트면 월드 좌표계) 값이다.
		glm::quat local_R(1.0f, 0.0f, 0.0f, 0.0f);
		const glm::mat4 pose = make_pose(model,local_R);
		const glm::vec3 child_pivot_in_parent = glm::vec3(pose * glm::vec4(model.world_pivot, 1.0f));
		//parent_anchor_pos:부모모델의 접점 child_pivot_in_parent:자식모델의 접점
		model.pivot_offset = parent_anchor_pos - child_pivot_in_parent;
		model.world_M_dirty = true;
	}

	void set_world_M(Model_Ref ref) {//AI생성
		Model* model = find_model(ref);
		if (model == nullptr) return;
		glm::quat local_R = { 1.0f,0.0f,0.0f ,0.0f };
		const glm::mat4 pose = make_pose(*model, local_R);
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
			model->world_R = glm::normalize(parent->world_R * local_R);
		}
		else { 
			model->world_pose_M = child_pose_in_parent;
			model->world_R = local_R;		//make_pose에서 이미 정규화 마침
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

	void translate(Model_Ref ref, MoveMode transe_type,glm::vec3 moveVector) {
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

	glm::mat4 make_pose(Model& model, glm::quat& local_R){
		glm::mat4 pose(1.0f);

		local_R = (
			glm::angleAxis(glm::radians(model.transform.rotation.x), glm::vec3(1, 0, 0)) *
			glm::angleAxis(glm::radians(model.transform.rotation.y), glm::vec3(0, 1, 0)) *
			glm::angleAxis(glm::radians(model.transform.rotation.z), glm::vec3(0, 0, 1))
			);	//transeform.rotation을 quat값으로 변환
		local_R = glm::normalize(local_R);//안해도되긴한다는데 혹시모르니까 정규화

		// 이 이동값은 부모 로컬 좌표계의 이동으로 해석합니다.
		pose = glm::translate(pose, model.transform.translate);
		pose = glm::translate(pose, model.world_pivot);

		pose = pose * glm::mat4_cast(local_R);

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

//카메라에 필요한 함수
//mat4::M=p*v를 호출
//eye는 가만히 있고, at이 이동하는 회전(Camera_Attachment_Type==eye)
//at는 가만히 있고 eye가 이동하는 회전(Camera_Attachment_Type==at)
// 
// eye랑 at을 일종의 로컬좌표계에 위치한다고 생각하면Camera_Attachment_Type가0,0에 위치
// parent.world_M*transe*localM
// 
// 부모의 위치를 eye로받는지 at으로 받는지는 Camera_Attachment_Type로 정한다
// 
// 외부에서 width와 height값을 입력받기
// 
//활성화할 카메라는 vector<Camera_Id> active로 저장한다.
//Camera_viewport는 외부에서 변경 가능하다.
//main에서 출력할 카메라의 설정 단계는 다음과같다.
//카메라생성->Camera_viewport설정-> vector<Camera_Id>temp에 id추가-> active.swap(temp)->출력
// Camera_projection는 출력할때만 필요한데Camera에서 빼고 따로 입력하는 방법은 없나?
// projection은?
//
class CameraStore {
private:
	std::unordered_map<Camera_Id, Camera> cameras_;		//카메라 리스트
	Camera_Id next_camera_id_ = 0;						//카메라 넘버
	std::optional<Camera_Id> active_camera_id_;			//활성화할 카메라 id값(vector로 넘길 예정)
	std::vector<Active_Camera_List> active_list;
	//출력시
	bool attach_parent(Camera& camera,  ModelStore&model_store) {
		if (camera.parent_attachment_info== std::nullopt) { return true; }
		model_store.update_dirty_world_matrices(camera.parent_attachment_info->parent_model_ref);
		Model* parent = model_store.find_model(camera.parent_attachment_info->parent_model_ref);
		if (parent == nullptr) {
			std::cerr << "create_camera, attach_parent not found parent model" << std::endl;
			return false;
		}

		// 부모의 world_M을 이용해 부착 위치를 계산
		glm::vec3 anchor_world = glm::vec3(parent->world_M * glm::vec4(camera.parent_attachment_info->pivot, 1.0f));
		// anchor_world를 Eye 또는 Target 위치에 적용
		return true;

	}

public:
	std::optional<Camera_Id> create_camera(Camera_Create_Info info, std::optional< Camera_Parent_Attachment>attachment) {
		Camera camera{};
		const Camera_Id id = next_camera_id_++;

		camera.attach_type = info.attachment_type;
		camera.look_distance = info.look_distance;

		camera.parent_attachment_info = attachment;	//부모의ref와 pivot위치가 설정됨
		camera.projecion_type = info.projection_type;
		camera.projection.fov = info.fov;
		camera.projection.near = info.near;
		camera.projection.far = info.far;

		auto [it, inserted] = cameras_.emplace(id, std::move(camera));
		if (!inserted) { return std::nullopt; }
		return id;
	}

	void camera_move(Camera_Id id, glm::vec3 move_delta) {
		Camera* camera = find_camera(id);
		camera->transform.translate += move_delta;
	}

	void camera_rotate(Camera_Id id, glm::vec3 rotate) {
		Camera* camera = find_camera(id);
		switch (camera->attach_type) {
		case Camera_Attachment_Type::Eye:

		}
	}
	//Camera_Attachment_Type==at이면 유의미한 함수
	void camera_distanse(Camera_Id id, float distanse_delta) {
		Camera* camera = find_camera(id);
		camera->look_distance += distanse_delta;
	}

	Camera* find_camera(Camera_Id id) {
		auto it = cameras_.find(id);
		if (it == cameras_.end()) { return nullptr; }
		return &it->second;
	}

	bool set_active_camera(Camera_Id id) {
		if (cameras_.find(id) == cameras_.end()) { return false; }
		active_camera_id_ = id;
		return true;
	}

	const std::vector<Active_Camera_List>& get_active_camera() {
		return active_list;
	}

	std::optional<glm::mat4> make_V_pose(Camera& camera, ModelStore& model_store) {
		// 카메라 로컬 회전
		glm::mat4 camera_rotation(1.0f);
		camera_rotation = glm::rotate(camera_rotation, glm::radians(camera.transform.rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
		camera_rotation = glm::rotate(camera_rotation, glm::radians(camera.transform.rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
		camera_rotation = glm::rotate(camera_rotation, glm::radians(camera.transform.rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));

		//벡터거리를 1로 맞춰 look_distance를 할 수 있도록 정규화
		const glm::vec3 direction_local = glm::normalize(glm::vec3(camera_rotation * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));			//0,0,-1을 정면으로 삼고 회전
		const glm::vec3 up_local = glm::normalize(glm::vec3(camera_rotation * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));					//0,1,0을 정면으로 삼고 회전

		// 부모가 없으면 translate를 월드 좌표의 부착점으로 취급한다.
		glm::vec3 anchor_world = camera.transform.translate;		//attach_type이 위치할 좌표
		glm::vec3 direction_world = direction_local;				//바라보는 방향(정규화처리)
		glm::vec3 up_world = up_local;								//up

		if (camera.parent_attachment_info.has_value()) {
			const Camera_Parent_Attachment& attachment = *camera.parent_attachment_info;
			model_store.update_dirty_world_matrices(attachment.parent_model_ref);
			Model* parent = model_store.find_model(attachment.parent_model_ref);

			if (parent == nullptr) {
				return std::nullopt;
			}

			const glm::mat4& parent_world_M = parent->world_M;
			const glm::mat3 parent_linear_M(parent_world_M);		//변환행렬에서 이동변환 제거

			// 부착점은 부모 모델 로컬 좌표의 점으로 변환한다.
			// translate는 attach_type 쪽 점에 적용하므로 pivot에 더한다.
			const glm::vec3 anchor_local = attachment.pivot + camera.transform.translate;

			anchor_world = glm::vec3(parent_world_M * glm::vec4(anchor_local, 1.0f));		//월드좌표계에서의 attch_type의 최종 위치

			// 부모의 회전·크기를 방향에 반영한 뒤 정규화한다.
			// 이후 look_distance를 곱하므로 월드 거리 자체는 유지된다.
			direction_world = glm::normalize(parent_linear_M * direction_local);	//부모의 회전,크기변환과 local방향을 곱한 후 부모의 크기를 없애기 위해 정규화

			up_world = parent_linear_M * up_local;

			// 비균일 크기 변환으로 up이 시선 방향과 기울어지는 것을 보정한다.
			up_world -= direction_world * glm::dot(up_world, direction_world);

			const float up_length = glm::length(up_world);ㅈㄹㅈㄹㄹㄷㅈ
			if (up_length <= 1e-6f) {
				return std::nullopt;
			}
			
			up_world /= up_length;
		}

		Camera_pose world{};

		switch (camera.attach_type) {
		case Camera_Attachment_Type::Eye:
			world.eye = anchor_world;
			world.at = world.eye + direction_world * camera.look_distance;
			break;

		case Camera_Attachment_Type::At:
			world.at = anchor_world;
			world.eye = world.at - direction_world * camera.look_distance;
			break;

		default:
			return std::nullopt;
		}

		world.up = up_world;

		return glm::lookAt(world.eye, world.at, world.up);
	}


	glm::mat4 make_camera_P(Camera_Id id, Camera_viewport info) {

	}
};