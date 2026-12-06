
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
#include<utility>//std::move 사용 하기위한 헤더
#include <cstdint>
#include <chrono>
#include <map>
#include <tuple>//std::uint64_t들을 사용하기 위한 헤더


#define MAX_LINE_LENGTH 512
using Model_GroupId = std::uint64_t;
using Model_Member = std::uint32_t;
using Camera_Id = std::uint64_t;

enum class Draw_Type { Points, Triangles, Lines };
enum class Model_Type { Line, Axis, Cube, HitboxCube, Plane, Spike, Crystal, Platform };
enum class MoveMode { Relative, Absolute };//model_set_world_position()에 사용됨 Relative:이동량, Absolute: 절대좌표
enum class ModelCategory { player, object, rotating_bar, move_platform};//모델 그룹의 카테고리
enum class Camera_Projection_Type { Ortho, Perspective };//직교투영, 원근투영
enum class Camera_Attachment_Type { Eye, At };//모델이 eye기준인지 at기준인지

struct Window_size {
	int width, height;
};

struct Mouse_Pos
{
	double mx;
	double my;
};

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
struct Camera_transform {
	glm::vec3 translate{ 0.0f };//attachment_type의 값에 적용함
	glm::vec3 rotation{ 0.0f };//attachment_type가 아닌값에 적용함
};
struct Camera_Parent_Attachment {
	Model_Ref parent_model_ref;	//카메라의 위치에 영향을 받을 부모모델
	glm::vec3 pivot;		//부모모델의 좌표계에서 어디에 위치할지
	glm::vec3 anchor_world;	//Camera_transform.translate에 더할 최종값
	bool keep_world_up = false;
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
	float x;            //출력시작값	whith랑 곱할 값
	float y;			//
	float width;      //출력너비,폭
	float height;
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
struct Camera_Create_Info {
	Camera_Projection_Type projection_type{ Camera_Projection_Type::Perspective };
	Camera_Attachment_Type attachment_type;
	float look_distance{ 1.0f };//eye와 at의 거리

	float fov{ 100.0f };
	float near{ 0.0f };;
	float far{ 100.0f };

	//Camera_viewport정보는 Active_Camera_List에 저장
};
struct Active_Camera_Info {
	Model_GroupId camera_id;
	Camera_viewport viewport;
};

struct Model {
	Model_Member model_id = 0;
	Model_Type model_type{};
	Draw_Type draw_type{};
	glm::vec3 color;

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
	glm::vec3 bounds_min{0.0f}, bounds_max{0.0f};
	bool world_M_dirty = true;
};
//모델 생성시 초기화 할때 사용하는 값
struct ModelCreateInfo {
	Model_Type model_type;
	Draw_Type draw_type;
	glm::vec3 color;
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
				model.bounds_min = base.min;
				model.bounds_max = base.max;
				model.is_on = true;
				return true;
			}
		}

		std::cerr << "not found model_type" << std::endl;
		return false;
	}

	void init_local_model(Model& model, const glm::vec3& local_axis, const glm::vec3& world_axis, const glm::vec3& size) const {
		const glm::vec3 local_pivot = -local_axis * size;

		model.local_M = glm::mat4(1.0f);
		model.local_M = glm::translate(model.local_M, local_pivot);
		model.local_M = glm::scale(model.local_M, size);
		model.world_pivot = glm::vec3(model.local_M * glm::vec4(world_axis, 1.0f));
	}
	void init_world_model(Model& model, std::optional<Model_Member> parent_id, const glm::vec3& parent_anchor_pos) {
		model.parent_id = parent_id;

		// parent_anchor_pos와 child_pivot_in_parent는 부모 로컬 좌표계(루트면 월드 좌표계) 값이다.
		glm::quat local_R{ 1.0f, 0.0f, 0.0f, 0.0f };
		const glm::mat4 pose = make_pose(model, local_R);
		const glm::vec3 child_pivot_in_parent = glm::vec3(pose * glm::vec4(model.world_pivot, 1.0f));
		//parent_anchor_pos:부모모델의 접점 child_pivot_in_parent:자식모델의 접점
		model.pivot_offset = parent_anchor_pos - child_pivot_in_parent;
		model.world_M_dirty = true;
	}

	void set_world_M(Model_Ref ref) {//AI생성
		Model* model = find_model(ref);
		if (model == nullptr) return;
		glm::quat local_R{ 1.0f, 0.0f, 0.0f, 0.0f };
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

		if(!model->world_M_dirty) {
			model->world_M_dirty = true;
			dirty_model_list.push_back(ref);
		}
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
		model.color = info.color;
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
	std::optional<ModelCategory> get_category(Model_Ref ref) const {
		const auto group = groups_.find(ref.group_id);
		if (group == groups_.end() || group->second.members.find(ref.model_id) == group->second.members.end())
			return std::nullopt;
		return group->second.category;
	}
	//모델 껏다켜는 함수
	bool toggle_model_at_order(size_t target_index) {
		std::vector<Model_GroupId> group_ids;
		group_ids.reserve(groups_.size());
		for (const auto& [group_id, group] : groups_) {
			group_ids.push_back(group_id);
		}
		std::sort(group_ids.begin(), group_ids.end());

		for (Model_GroupId group_id : group_ids) {
			ModelGroup& group = groups_.at(group_id);
			if (target_index >= group.creation_order.size()) {
				target_index -= group.creation_order.size();
				continue;
			}

			const Model_Member member_id = group.creation_order[target_index];
			auto model_it = group.members.find(member_id);
			if (model_it == group.members.end()) return false;
			model_it->second.is_on = !model_it->second.is_on;
			return true;
		}
		return false;
	}
	
	void translate(Model_Ref ref, MoveMode transe_type, glm::vec3 moveVector) {
		auto model = find_model(ref);
		if (model == nullptr) {
			std::cerr << "model_set_translate<<find_model() cannot found model";
			return;
		}
		if (transe_type == MoveMode::Relative) { model->transform.translate += moveVector; }
		else { model->transform.translate = moveVector; }
		mark_subtree_dirty(ref);
	}
	void move(Model_Ref ref, const glm::vec3& delta) {
		if(delta==glm::vec3(0)) return;
		translate(ref, MoveMode::Relative, delta);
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
		move(ref, move_dir * speed);
	}
	void rotate(Model_Ref ref, const glm::vec3& delta_rotate) {
		if(delta_rotate==glm::vec3(0)) return;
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


	glm::mat4 make_pose(Model& model, glm::quat& local_R) {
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

std::optional< glm::mat4 >retrun_M(Model_Ref ref) {
		update_dirty_world_matrices(ref);
		auto model = find_model(ref);
		if (model == nullptr) {
			std::cerr << "return_M, cannot found model_ref";
			return std::nullopt;
		}

		return model->world_M;
	}

	void update_dirty_world_matrices(std::optional<Model_Ref> update_ref) {
		// creation_order는 부모가 자식보다 먼저 생성된다는 전제에서 부모-자식 순서를 보장한다.

		if (update_ref.has_value()) {
			auto model_ptr = find_model(*update_ref);		//갱신할 모델의 포인터 생성
			if (model_ptr == nullptr) return;
			if (model_ptr->world_M_dirty == false) { return; }		//모델의 갱신여부가 false면 리턴
			if (model_ptr->parent_id) {		//갱신할 모델이 부모가 있으면
				update_dirty_world_matrices(Model_Ref{ update_ref->group_id,*model_ptr->parent_id });	//부모모델의 갱신 함수 호출
			}
			set_world_M(*update_ref);						//갱신
			return;
		}


		for (const Model_Ref& ref : dirty_model_list) {
			update_dirty_world_matrices(ref);
		}
		dirty_model_list.clear(); // 용량 유지
	}

	Model_transform get_transe_info(const Model_Ref ref) {
		auto model = find_model(ref);
		return model->transform;
	}

	//모델 순회 함수
	template <typename Function>
	void for_each_model(Function&& function) const {
		for (const auto& [group_id, group] : groups_) {
			for (Model_Member member_id : group.creation_order) {
				const auto model_it = group.members.find(member_id);
				if (model_it != group.members.end()) {
					function(Model_Ref{ group_id, member_id },
						model_it->second);
				}
			}
		}
	}
};

class CameraStore {
private:
	std::unordered_map<Camera_Id, Camera> cameras_;		//카메라 리스트
	Camera_Id next_camera_id_ = 0;						//카메라 넘버
	std::vector<Active_Camera_Info> active_list;		//활성화할 카메라 id값(vector로 넘길 예정)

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
		camera->transform.rotation += rotate;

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

	bool add_active(Camera_Id& id, Camera_viewport view_port) {
		Active_Camera_Info info{ id, view_port.x, view_port.y, view_port.width,view_port.height };
		active_list.push_back(info);
		return true;
	}

	void remove_active(Camera_Id& id) {
		for (auto it = active_list.begin(); it != active_list.end();) {
			if (it->camera_id == id) {
				it = active_list.erase(it);
			}
			else {
				++it;
			}
		}
	}
	void select_camera(Camera_Id id) {
		active_list.clear();
		Camera_viewport viewport{ 0.0f, 0.0f, 1.0f, 1.0f };
		add_active(id, viewport);
	}

	Camera_transform get_transform_info(Camera_Id id) {
		Camera* camera = find_camera(id);
		return camera->transform;
	}

	std::optional<glm::mat4> make_VP_pose(const Active_Camera_Info& active, ModelStore& model_store,Window_size win_size) {
		Camera *camera = find_camera(active.camera_id);
		// 카메라 로컬 회전
		glm::quat camera_local_R{ 1.0f, 0.0f, 0.0f, 0.0f };
		camera_local_R = glm::normalize(
			glm::angleAxis(glm::radians(camera->transform.rotation.x), glm::vec3(1, 0, 0)) *
			glm::angleAxis(glm::radians(camera->transform.rotation.y), glm::vec3(0, 1, 0)) *
			glm::angleAxis(glm::radians(camera->transform.rotation.z), glm::vec3(0, 0, 1)
			));

		//벡터거리를 1로 맞춰 look_distance를 할 수 있도록 정규화


		glm::vec3 anchor_world = camera->transform.translate;		//attach_type이 위치할 좌표
		glm::quat camera_world_R = camera_local_R;					//바라보는 방향(정규화처리)

		if (camera->parent_attachment_info.has_value()) {
			const Camera_Parent_Attachment& attachment = *camera->parent_attachment_info;
			model_store.update_dirty_world_matrices(attachment.parent_model_ref);
			Model* parent = model_store.find_model(attachment.parent_model_ref);

			if (parent == nullptr) {
				std::cerr << "make_V_pose, no parent" << std::endl;
				return std::nullopt;
			}

			const glm::vec3 anchor_local = attachment.pivot + camera->transform.translate;	// pivot과 translate는 부모 로컬 좌표의 위치로 취급한다.
			anchor_world = glm::vec3(parent->world_M * glm::vec4(anchor_local, 1.0f));		// 부착 위치에는 부모의 이동·회전·크기를 모두 적용한다.
			camera_world_R = glm::normalize(parent->world_R * camera_local_R);				// 카메라 방향에는 부모의 크기를 제외한 월드 회전을 적용한다.


		}

		const glm::vec3 direction_world = glm::normalize(camera_world_R * glm::vec3(0.0f, 0.0f, -1.0f));
		const glm::vec3 up_world = glm::normalize(camera_world_R * glm::vec3(0.0f, 1.0f, 0.0f));
		Camera_pose world{};

		switch (camera->attach_type) {
		case Camera_Attachment_Type::Eye:
			world.eye = anchor_world;
			world.at = world.eye + direction_world * camera->look_distance;
			break;

		case Camera_Attachment_Type::At:
			world.at = anchor_world;
			world.eye = world.at - direction_world * camera->look_distance;
			break;

		default:
			std::cerr << "make_V_pose, worng Camera_Attachment_Type" << std::endl;
			return std::nullopt;
		}

		world.up = up_world;
		if (camera->parent_attachment_info && camera->parent_attachment_info->keep_world_up) {
			const glm::vec3 right = glm::cross(direction_world, glm::vec3(0.0f, 1.0f, 0.0f));
			// 시선이 거의 수직이면 lookAt의 외적이 불안정해지므로 기존 up을 사용한다.
			if (glm::dot(right, right) > 1e-6f) {	//카메라의 시선이 0,1,0와 평행하지 않으면
				world.up = glm::vec3 (0.0f, 1.0f, 0.0f);				//up을 0,1,0으로 고정(이거 안하고 up을 회전돌리면 시야가 흔들림)
			}
		}

		glm::mat4 V= glm::lookAt(world.eye, world.at, world.up);
		Camera_viewport viewport_info = active.viewport;
		float aspect = (win_size.height* viewport_info.height > 0) ? static_cast<float>(win_size.width* viewport_info.width) / static_cast<float>(win_size.height* viewport_info.height) : 1.0f;
		glm::mat4 P = glm::perspective(camera->projection.fov, aspect, camera->projection.near, camera->projection.far);

		return P*V;
	}

	const std::vector<Active_Camera_Info>& get_active_camera_list() {//
		return active_list;
	}



};

GLuint instance_buffer = 0;
struct Render_Instance { glm::mat4 transform; glm::vec3 color; };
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
#define MAP_WIDEN_IMPL(text) L##text
#define MAP_WIDEN(text) MAP_WIDEN_IMPL(text)
std::filesystem::path asset_path(const char* filename) {
	const auto source=std::filesystem::path(MAP_WIDEN(__FILE__)).parent_path()/filename;
	if (std::filesystem::exists(source)) return source;
	for (auto dir=std::filesystem::current_path(); !dir.empty();) {
		for (const auto& candidate : {dir/filename,dir/"Project1"/filename})
			if (std::filesystem::exists(candidate)) return candidate;
		const auto parent=dir.parent_path();
		if (parent==dir) break;
		dir=parent;
	}
	return std::filesystem::path(filename);
}

bool read_obj_file(const char* filename, Base_models& models, Model_Type type)	 {
	// 실행 디렉터리가 달라도 프로젝트 폴더의 cube.obj를 찾습니다.
	const auto path=asset_path(filename);
	FILE* file = nullptr;
	if (_wfopen_s(&file, path.c_str(), L"r") != 0 || file == nullptr) {
		std::cerr << "OBJ 파일 열기 실패: " << filename << '\n';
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
	// crystal.obj의 아래쪽 면은 역방향이다. 볼록 crystal의 중심 기준으로 CCW를 맞춘다.
	if (type == Model_Type::Crystal) {
		const glm::vec3 center = (min_pos + max_pos) * 0.5f;
		for (size_t i = befor_ebo_size; i + 2 < models.ebo_buffer.size(); i += 3) {
			const auto a = models.vbo_buffer[models.ebo_buffer[i]];
			const auto b = models.vbo_buffer[models.ebo_buffer[i + 1]];
			const auto c = models.vbo_buffer[models.ebo_buffer[i + 2]];
			if (glm::dot(glm::cross(b-a,c-a),(a+b+c)/3.0f-center) < 0.0f)
				std::swap(models.ebo_buffer[i + 1], models.ebo_buffer[i + 2]);
		}
	}

	models.base_info.push_back(base);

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

glm::mat4 make_child_pose_in_parent(const Model& model) {//부모 모델에 맞춰 자식모델의 변환행렬 반환
	//자식모델이 rotate하거나 scale할때 갱신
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

// 셰이더 소스 파일을 읽어 문자열로 반환합니다.
std::string filetobuf(const char* filename) {
	const auto path=asset_path(filename);
	std::ifstream file(path);
	if (!file) throw std::runtime_error(std::string("셰이더 파일 열기 실패: ") + filename);
	std::ostringstream contents;
	contents << file.rdbuf();
	return contents.str();
}

// 셰이더 컴파일과 프로그램 링크를 수행합니다.
GLuint make_shaderProgram() {
	const std::string vertexSource = R"(#version 330 core
layout(location=0) in vec3 vPos;
layout(location=1) in mat4 instanceTransform;
layout(location=5) in vec3 instanceColor;
out vec3 color;
void main(){gl_Position=instanceTransform*vec4(vPos,1.0);color=instanceColor;}
)";
	const std::string fragmentSource = R"(#version 330 core
in vec3 color;
out vec4 FragColor;
void main(){FragColor=vec4(color,1.0);}
)";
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


	glGenBuffers(1,&instance_buffer);
	glBindBuffer(GL_ARRAY_BUFFER,instance_buffer);
	for(GLuint i=0;i<4;++i) {
		glEnableVertexAttribArray(1+i);
		glVertexAttribPointer(1+i,4,GL_FLOAT,GL_FALSE,sizeof(Render_Instance),reinterpret_cast<void*>(sizeof(glm::vec4)*i));
		glVertexAttribDivisor(1+i,1);
	}
	glEnableVertexAttribArray(5);
	glVertexAttribPointer(5,3,GL_FLOAT,GL_FALSE,sizeof(Render_Instance),reinterpret_cast<void*>(offsetof(Render_Instance,color)));
	glVertexAttribDivisor(5,1);
	glGenBuffers(1, &EBO_index);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO_index);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, models.ebo_buffer.size() * sizeof(unsigned int), models.ebo_buffer.data(), GL_STATIC_DRAW);
}

// PDF의 M, V, P 좌표계 변환을 합성해 셰이더에 전달하고 켜진 면만 그립니다.
// OpenGL 클립 공간의 6개 평면 중 하나의 바깥에 8개 꼭짓점이 모두 있으면 제외한다.
// 경계에 걸친 모델은 남기는 보수적인 판정이며, 부모가 제외되어도 자식은 독립 검사한다.
bool outside_frustum(const glm::mat4& clip_from_local, const glm::vec3& minimum,
	const glm::vec3& maximum) {
	std::array<bool,6> all_outside{true,true,true,true,true,true};
	for (int corner=0; corner<8; ++corner) {
		const glm::vec4 p = clip_from_local * glm::vec4(
			corner&1 ? maximum.x : minimum.x,
			corner&2 ? maximum.y : minimum.y,
			corner&4 ? maximum.z : minimum.z, 1.0f);
		const std::array<float,6> distances{p.w+p.x,p.w-p.x,p.w+p.y,p.w-p.y,p.w+p.z,p.w-p.z};
		for (size_t i=0;i<distances.size();++i)
			all_outside[i] = all_outside[i] && distances[i] < -1e-5f;
	}
	return std::any_of(all_outside.begin(),all_outside.end(),[](bool value){return value;});
}

enum class Perf_Section { Support, Motion, Render, Swap, Count };
std::array<double,4> section_ms{};
struct Section_Timer {
	Perf_Section section; std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
	~Section_Timer() { section_ms[static_cast<size_t>(section)]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count(); }
};
void swap_frame(GLFWwindow* window) { Section_Timer timer{Perf_Section::Swap}; glfwSwapBuffers(window); }

void drawScene(int width, int height, ModelStore& models, CameraStore& camera_store,const Window_size& win_size) {
	Section_Timer timer{Perf_Section::Render};
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glUseProgram(shaderProgramID);
	using Batch_Key=std::tuple<uintptr_t,GLsizei,GLenum,GLenum>;
	static std::map<Batch_Key,std::vector<Render_Instance>> batches;
	glBindVertexArray(VAO);


	for (const Active_Camera_Info& active : camera_store.get_active_camera_list()) {
		std::optional<glm::mat4> VP=camera_store.make_VP_pose(active, models, win_size);
		if (!VP.has_value()) { return; }

		GLint x = active.viewport.x * win_size.width;
		GLint y = active.viewport.y * win_size.height;
		GLsizei w = active.viewport.width * win_size.width;
		GLsizei h = active.viewport.height * win_size.height;
		glViewport(x, y, w, h);		//뷰포트 설정

		for(auto& [key,instances]:batches) instances.clear();
		models.for_each_model([&](Model_Ref ref,const Model& model) {
			if(!model.is_on || model.model_type==Model_Type::HitboxCube || model.ebo_size==0) return;
			const glm::mat4 transform=*VP*model.world_M;
			if(outside_frustum(transform,model.bounds_min,model.bounds_max)) return;
			const GLenum mode=model.draw_type==Draw_Type::Lines?GL_LINES:GL_TRIANGLES;
			const GLenum winding=glm::determinant(glm::mat3(model.world_M))<0?GL_CW:GL_CCW;
			batches[{reinterpret_cast<uintptr_t>(model.ebo_offset),static_cast<GLsizei>(model.ebo_size),mode,winding}].push_back({transform,model.color});
		});
		for(const auto& [key,instances]:batches) {
			if(instances.empty()) continue;
			const auto [offset,count,mode,winding]=key;
			glFrontFace(winding);
			glBindBuffer(GL_ARRAY_BUFFER,instance_buffer);
			glBufferData(GL_ARRAY_BUFFER,instances.size()*sizeof(Render_Instance),instances.data(),GL_STREAM_DRAW);
			glDrawElementsInstanced(mode,count,GL_UNSIGNED_INT,reinterpret_cast<void*>(offset),static_cast<GLsizei>(instances.size()));
		}
	}
}

using Model_Refs = std::unordered_map<std::string, std::optional<Model_Ref>>;
using Camera_Refs = std::unordered_map<std::string, std::optional<Camera_Id>>;
using Animation_Flags = std::unordered_map<std::string, bool>;

struct Ground_State {
	bool grounded = false;
	std::optional<Model_Ref> support_ref;
	glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
	bool rotating_support = false;
};

struct Animation_State {
	double start_time;
	double last_frame_time;
	double walk_elapsed;
	std::optional<Mouse_Pos> previous_mouse_pos;
	Ground_State ground;
	float vertical_velocity = 0.0f;
	bool jump_requested = false;
};

struct Key_Callback_State {
	ModelStore& model_store;
	const Model_Refs& model_refs;
	Animation_Flags& animation_on;
	Animation_State& animation_state;
	bool event_active = false;
	bool switch_camera = false;
};

// 숫자키 1~6은 ModelStore의 생성 순서에 따라 해당 모델의 표시 상태를 토글합니다.
void key_callback(GLFWwindow* window, int key, int, int action, int) {
	if (action != GLFW_PRESS) return; // 키를 누르고 있는 동안 반복 전환되지 않도록 최초 누름만 처리합니다.

	auto* state = static_cast<Key_Callback_State*>(glfwGetWindowUserPointer(window));
	if (state == nullptr) return;
	auto* model_store = &state->model_store;

	const Model_Ref ref = state->model_refs.at("body").value();
	const Model_Ref ref_r = state->model_refs.at("left_leg").value();
	const Model_Ref ref_l = state->model_refs.at("right_leg").value();
	switch (key) {
	case GLFW_KEY_ESCAPE:
		glfwSetWindowShouldClose(window, GLFW_TRUE);
		return;
	case GLFW_KEY_SPACE:
		if (!state->event_active) state->animation_state.jump_requested = true;
		return;
	case GLFW_KEY_5:
		if (!state->event_active) state->switch_camera = true;
		return;
	default:
		return;
	}
}
struct Moving_Platform {
	Model_Ref model_ref;
	Model_Ref hitbox_ref;
	glm::vec3 start_pos;
	glm::vec3 end_pos;
	float speed = 2.0f;
	float distance = 0.0f;
	bool toward_end = true;
};

// 끝점을 넘는 프레임은 왕복 경로를 나누어 검사한다.
std::vector<glm::vec3> advance_platform(Moving_Platform& platform, float dt) {
	std::vector<glm::vec3> segments;
	const glm::vec3 path = platform.end_pos - platform.start_pos;
	const float length = glm::length(path);
	if (length <= 1e-6f || platform.speed <= 0.0f || dt <= 0.0f) return segments;
	const glm::vec3 direction = path / length;
	float remaining = platform.speed * dt;
	while (remaining > 0.0f) {
		const float available = platform.toward_end ? length - platform.distance : platform.distance;
		const float travel = std::min(remaining, available);
		if (travel > 0.0f) {
			segments.push_back(direction * (platform.toward_end ? travel : -travel));
			platform.distance += platform.toward_end ? travel : -travel;
			remaining -= travel;
		}
		if (travel >= available) {
			platform.distance = platform.toward_end ? length : 0.0f;
			platform.toward_end = !platform.toward_end;
		}
	}
	return segments;
}

bool make_model(const Base_models&, ModelStore& model_store, Model_Refs& model_refs,
	std::vector<Model_Ref>& Obstacles, std::vector<Model_Ref>& Obstacles_rotate,
	std::vector<Model_Ref>& Supports, std::vector<Moving_Platform>& moving_platforms);
bool add_camera(CameraStore& camera_store, Camera_Refs& camera_refs, const Model_Refs& model_refs);

void game_over(ModelStore& model_store, Model_Ref body_ref) {
	model_store.translate(body_ref, MoveMode::Absolute, glm::vec3(0.0f, 2.0f, 0.0f));
}

glm::vec3 hitbox_world_radius(const glm::mat4& world) {
	// 단위 큐브의 각 축을 월드 축에 투영해 AABB의 반 크기를 구한다.
	return 0.5f * (glm::abs(glm::vec3(world[0])) + glm::abs(glm::vec3(world[1]))
		+ glm::abs(glm::vec3(world[2])));
}

struct Sweep_Hit {
	float time;
	glm::vec3 normal;
	float penetration_depth = 0.0f;
};

std::optional<Sweep_Hit> sweep_hitboxes(const glm::mat4& moving, const glm::mat4& obstacle,
	const glm::vec3& delta, bool allow_escape = false) {
	const std::array<glm::vec3, 3> moving_edges{
		glm::vec3(moving[0]) * 0.5f, glm::vec3(moving[1]) * 0.5f, glm::vec3(moving[2]) * 0.5f
	};
	const std::array<glm::vec3, 3> obstacle_edges{
		glm::vec3(obstacle[0]) * 0.5f, glm::vec3(obstacle[1]) * 0.5f, glm::vec3(obstacle[2]) * 0.5f
	};
	const glm::vec3 center_delta(moving[3] - obstacle[3]);
	float enter = 0.0f;
	float leave = 1.0f;
	float min_depth = std::numeric_limits<float>::infinity();
	float escape_speed = 0.0f;
	glm::vec3 contact_normal(0.0f);
	glm::vec3 overlap_normal(0.0f);

	// 각 SAT 축에서 투영이 겹치는 시간 구간의 교집합을 구한다.
	const auto overlaps_on_axis = [&](const glm::vec3& direction) {
		const float length = glm::length(direction);
		if (length <= 1e-8f) return true;
		const glm::vec3 axis = direction / length;
		float radius = 0.0f;
		for (size_t i = 0; i < moving_edges.size(); ++i) {
			radius += std::abs(glm::dot(moving_edges[i], axis))
				+ std::abs(glm::dot(obstacle_edges[i], axis));
		}

		const float distance = glm::dot(center_delta, axis);
		const float speed = glm::dot(delta, axis);
		const float depth = radius - std::abs(distance);
		const float outward_speed = distance == 0.0f ? std::abs(speed) : std::copysign(1.0f, distance) * speed;
		if (depth < min_depth || (depth == min_depth && outward_speed > escape_speed)) {
			min_depth = depth;
			escape_speed = outward_speed;
			overlap_normal = axis * std::copysign(1.0f, distance);
		}
		if (std::abs(speed) <= 1e-8f) return depth >= 0.0f;

		float near_time = (-radius - distance) / speed;
		float far_time = (radius - distance) / speed;
		if (near_time > far_time) std::swap(near_time, far_time);
		if (near_time >= enter) {
			enter = near_time;
			contact_normal = axis * (speed > 0.0f ? -1.0f : 1.0f);
		}
		leave = std::min(leave, far_time);
		return enter <= leave;
	};

	for (size_t i = 0; i < moving_edges.size(); ++i) {
		const size_t next = (i + 1) % moving_edges.size();
		const size_t last = (i + 2) % moving_edges.size();
		if (!overlaps_on_axis(glm::cross(moving_edges[next], moving_edges[last]))
			|| !overlaps_on_axis(glm::cross(obstacle_edges[next], obstacle_edges[last]))) {
			return std::nullopt;
		}
		for (const glm::vec3& edge : obstacle_edges) {
			if (!overlaps_on_axis(glm::cross(moving_edges[i], edge))) return std::nullopt;
		}
	}

	if (allow_escape && min_depth >= 0.0f
		&& (escape_speed > 0.0f || (min_depth <= 1e-5f && escape_speed == 0.0f))) {
		return std::nullopt;
	}
	return Sweep_Hit{ enter, min_depth >= 0.0f ? overlap_normal : contact_normal,
		std::max(0.0f, min_depth) };
}

struct Motion_Contacts {
	bool floor = false;
	bool ceiling = false;
};

// platform.obj는 평평한 윗면을 가진 볼록 메시다. OBB는 후보 검사에만 사용한다.
struct Platform_Geometry {
	std::vector<glm::vec3> vertices, normals, edges;
} platform_geometry;
uint64_t platform_geometry_revision = 0;

void add_direction(std::vector<glm::vec3>& list, glm::vec3 v) {
	if (glm::length(v) < 1e-6f) return;
	v = glm::normalize(v);
	for (const auto& old : list) if (std::abs(glm::dot(old, v)) > 0.999999f) return;
	list.push_back(v);
}

void prepare_platform_geometry(const Base_models& bases) {
	++platform_geometry_revision; platform_geometry={};
	struct Edge { unsigned a,b; glm::vec3 normal; bool boundary=true; bool crease=false; };
	std::map<std::pair<unsigned,unsigned>,Edge> adjacency;
	for(const auto& base:bases.base_info) {
		if(base.model_type!=Model_Type::Platform) continue;
		for(size_t i=base.model_offset_list;i<base.model_offset_list+base.model_ebo_size;i+=3) {
			unsigned ids[3]; glm::vec3 p[3];
			for(int j=0;j<3;++j) {
				p[j]=bases.vbo_buffer[bases.ebo_buffer[i+j]];
				auto it=std::find_if(platform_geometry.vertices.begin(),platform_geometry.vertices.end(),
					[&](glm::vec3 v){return glm::length(v-p[j])<1e-6f;});
				ids[j]=static_cast<unsigned>(it-platform_geometry.vertices.begin());
				if(it==platform_geometry.vertices.end()) platform_geometry.vertices.push_back(p[j]);
			}
			glm::vec3 n=glm::cross(p[1]-p[0],p[2]-p[0]);
			if(glm::length(n)<1e-6f) continue;
			n=glm::normalize(n); add_direction(platform_geometry.normals,n);
			for(int j=0;j<3;++j) {
				unsigned a=ids[j],b=ids[(j+1)%3]; if(a>b) std::swap(a,b);
				auto [it,inserted]=adjacency.emplace(std::make_pair(a,b),Edge{a,b,n});
				if(!inserted) {
					it->second.boundary=false;
					if(glm::length(glm::cross(it->second.normal,n))>1e-6f) it->second.crease=true;
				}
			}
		}
	}
	for(const auto& [key,e]:adjacency)
		if(e.boundary||e.crease) add_direction(platform_geometry.edges,platform_geometry.vertices[e.b]-platform_geometry.vertices[e.a]);
}

struct Collision_Metrics {
	uint64_t cache_hits=0, rebuilds=0, translations=0, broad_rejects=0, narrow_tests=0;
} collision_metrics;

bool swept_bounds_overlap(const glm::mat4& moving, const glm::mat4& obstacle, const glm::vec3& delta) {
	const glm::vec3 center(moving[3]), target=center+delta, other(obstacle[3]);
	const glm::vec3 radius=hitbox_world_radius(moving), other_radius=hitbox_world_radius(obstacle);
	const glm::vec3 lo=glm::min(center,target)-radius, hi=glm::max(center,target)+radius;
	for(int i=0;i<3;++i)
		if(hi[i] < other[i]-other_radius[i]-1e-5f || lo[i] > other[i]+other_radius[i]+1e-5f) return false;
	return true;
}

struct Frame_Profiler {
	using Clock=std::chrono::steady_clock;
	Clock::time_point start=Clock::now();
	~Frame_Profiler() {
		static int frames=0; static double total=0, worst=0;
		const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
		total+=ms; worst=std::max(worst,ms);
		if(++frames==120) {
			std::cout<<"[perf] frame avg/max ms: "<<total/frames<<"/"<<worst
				<<" cache hit/rebuild/translate: "<<collision_metrics.cache_hits<<"/"
				<<collision_metrics.rebuilds<<"/"<<collision_metrics.translations
				<<" AABB rejected/SAT tested: "<<collision_metrics.broad_rejects<<"/"
				<<collision_metrics.narrow_tests
				<<" support/motion/render/swap avg ms: "<<section_ms[0]/frames<<"/"<<section_ms[1]/frames<<"/"<<section_ms[2]/frames<<"/"<<section_ms[3]/frames<<std::endl;
			section_ms={};
			frames=0; total=worst=0; collision_metrics={};
		}
	}
};

struct Axis_Range { glm::vec3 axis; float lo,hi; };
struct Solid_Collider {
	glm::mat4 world{ 1.0f }; // 후보 검사에 사용하는 OBB
	std::vector<glm::vec3> vertices, normals, edges;
	std::vector<glm::vec3> top_ring, footprint_axes;
	mutable glm::mat3 cached_body_basis{0.0f};
	mutable bool axes_ready=false;
	mutable std::vector<Axis_Range> sat_ranges;
	void prepare_top() {
		top_ring.clear(); footprint_axes.clear();
		float top=-std::numeric_limits<float>::infinity();
		for(const auto& v:vertices) top=std::max(top,v.y);
		for(const auto& v:vertices) if(top-v.y<1e-5f) top_ring.push_back(v);
		for(const auto& e:edges) if(std::abs(e.y)<1e-5f) add_direction(footprint_axes,glm::cross(glm::vec3(0,1,0),e));
	}
	void translate(const glm::vec3& delta) {
		world[3] += glm::vec4(delta, 0.0f);
		for (auto& v : vertices) v += delta;
		for (auto& v : top_ring) v += delta;
	}
};

// 캐시 참조가 재해시 후에도 유지되는 unordered_map을 사용한다.
const Solid_Collider& make_collider(ModelStore& models, Model_Ref hitbox_ref) {
	struct Entry { glm::mat4 mesh{1}; Solid_Collider collider; bool initialized=false; uint64_t revision=0; };
	static ModelStore* owner=nullptr;
	static std::unordered_map<Model_GroupId,std::unordered_map<Model_Member,Entry>> cache;
	if(owner!=&models) { cache.clear(); owner=&models; }
	auto& entry=cache[hitbox_ref.group_id][hitbox_ref.model_id];
	if(entry.revision!=platform_geometry_revision) { entry.initialized=false; entry.revision=platform_geometry_revision; }
	const glm::mat4 world=models.retrun_M(hitbox_ref).value();
	const Model* hitbox=models.find_model(hitbox_ref);
	std::optional<glm::mat4> mesh;
	if(hitbox && hitbox->parent_id) {
		const Model_Ref parent_ref{hitbox_ref.group_id,*hitbox->parent_id};
		const Model* parent=models.find_model(parent_ref);
		if(parent && parent->model_type==Model_Type::Platform) mesh=models.retrun_M(parent_ref);
	}
	const glm::mat4 shape=mesh.value_or(world);
	if(entry.initialized && entry.mesh==shape && entry.collider.world==world) {
		++collision_metrics.cache_hits; return entry.collider;
	}
	if(entry.initialized && glm::mat3(entry.mesh)==glm::mat3(shape)
		&& glm::mat3(entry.collider.world)==glm::mat3(world)
		&& glm::length(glm::vec3(shape[3]-entry.mesh[3])-glm::vec3(world[3]-entry.collider.world[3])) < 1e-5f) {
		entry.collider.translate(glm::vec3(shape[3]-entry.mesh[3]));
		entry.collider.world=world; entry.mesh=shape;
		++collision_metrics.translations; return entry.collider;
	}
	++collision_metrics.rebuilds;
	entry.collider={}; entry.collider.world=world; entry.mesh=shape; entry.initialized=true;
	if(mesh) {
		const glm::mat3 normal_matrix=glm::transpose(glm::inverse(glm::mat3(*mesh)));
		entry.collider.vertices.reserve(platform_geometry.vertices.size());
		for(const auto& v:platform_geometry.vertices) entry.collider.vertices.push_back(glm::vec3(*mesh*glm::vec4(v,1)));
		for(const auto& n:platform_geometry.normals) add_direction(entry.collider.normals,normal_matrix*n);
		for(const auto& e:platform_geometry.edges) add_direction(entry.collider.edges,glm::mat3(*mesh)*e);
	}
	entry.collider.prepare_top();
	return entry.collider;
}

std::optional<Sweep_Hit> sweep_collider(const glm::mat4& moving, const Solid_Collider& solid,
	const glm::vec3& delta, bool allow_escape = false) {
	if(!swept_bounds_overlap(moving,solid.world,delta)) {
		++collision_metrics.broad_rejects; return std::nullopt;
	}
	++collision_metrics.narrow_tests;
	if (solid.vertices.empty()) return sweep_hitboxes(moving, solid.world, delta, allow_escape);
	if (!sweep_hitboxes(moving, solid.world, delta)) return std::nullopt;
	const glm::vec3 center(moving[3]);
	const std::array<glm::vec3, 3> edges{ glm::vec3(moving[0]) * 0.5f, glm::vec3(moving[1]) * 0.5f, glm::vec3(moving[2]) * 0.5f };
	float enter = 0, leave = 1, depth = std::numeric_limits<float>::infinity();
	glm::vec3 normal(0), overlap_normal(0);
	if(!solid.axes_ready || solid.cached_body_basis!=glm::mat3(moving)) {
		std::vector<glm::vec3> axes;
		for(int i=0;i<3;++i) add_direction(axes,glm::cross(edges[(i+1)%3],edges[(i+2)%3]));
		for(const auto& n:solid.normals) add_direction(axes,n);
		for(const auto& e:solid.edges) for(const auto& b:edges) add_direction(axes,glm::cross(e,b));
		solid.sat_ranges.clear(); solid.sat_ranges.reserve(axes.size());
		for(const auto& axis:axes) {
			float lo=std::numeric_limits<float>::infinity(),hi=-lo;
			for(const auto& v:solid.vertices) {float p=glm::dot(v-glm::vec3(solid.world[3]),axis);lo=std::min(lo,p);hi=std::max(hi,p);}
			solid.sat_ranges.push_back({axis,lo,hi});
		}
		solid.cached_body_basis=glm::mat3(moving); solid.axes_ready=true;
	}
	const auto test_axis = [&](const Axis_Range& range) {
		const glm::vec3 axis=range.axis;
		const float offset=glm::dot(glm::vec3(solid.world[3]),axis);
		const float lo=range.lo+offset,hi=range.hi+offset;
		float radius = 0; for (const auto& e : edges) radius += std::abs(glm::dot(e, axis));
		const float c = glm::dot(center, axis), speed = glm::dot(delta, axis);
		const float positive = hi - (c - radius), negative = (c + radius) - lo;
		const float local_depth = std::min(positive, negative);
		if (local_depth < depth) { depth = local_depth; overlap_normal = positive < negative ? axis : -axis; }
		if (std::abs(speed) < 1e-8f) return local_depth >= 0;
		float near = (lo - radius - c) / speed, far = (hi + radius - c) / speed;
		if (near > far) std::swap(near, far);
		if (near >= enter) { enter = near; normal = speed > 0 ? -axis : axis; }
		leave = std::min(leave, far);
		return enter <= leave;
	};
	for(const auto& range:solid.sat_ranges) if(!test_axis(range)) return std::nullopt;
	if (depth >= 0) {
		normal = overlap_normal;
		const float outward = glm::dot(delta, normal);
		if (allow_escape && (outward > 0 || (depth <= 1e-5f && outward >= -1e-8f))) return std::nullopt;
	}
	return Sweep_Hit{ enter, normal, std::max(0.0f, depth) };
}

bool has_platform_footprint(const glm::mat4& body, const Solid_Collider& solid) {
	if (solid.vertices.empty()) return true;
	// 각 윗면 경계의 수평 분리축에서 면적이 있는 겹침만 인정한다.
	const auto& ring=solid.top_ring;
	if (ring.size() < 3) return false;
	const auto check = [&](glm::vec3 axis) {
		axis.y = 0; if (glm::length(axis) < 1e-6f) return true; axis = glm::normalize(axis);
		float lo = 1e30f, hi = -1e30f;
		for (const auto& v : ring) { float p = glm::dot(v, axis); lo = std::min(lo,p); hi = std::max(hi,p); }
		float c = glm::dot(glm::vec3(body[3]), axis);
		float r = 0.5f * (std::abs(glm::dot(glm::vec3(body[0]),axis)) + std::abs(glm::dot(glm::vec3(body[2]),axis)));
		return std::min(hi,c+r)-std::max(lo,c-r) > 1e-6f;
	};
	if (!check(glm::vec3(body[0])) || !check(glm::vec3(body[2]))) return false;
	for (const auto& axis : solid.footprint_axes) if (!check(axis)) return false;
	return true;
}

// 정적 충돌체만 격자에 저장한다. 움직이는 충돌체는 매 단계 별도로 검사한다.
struct Static_Collider_Grid {
	using Cell=std::tuple<int,int,int>;
	std::map<Cell,std::vector<size_t>> cells;
	std::vector<const Solid_Collider*> items, candidates;
	std::vector<glm::mat4> worlds;
	std::vector<bool> found;
	Cell last_lo{},last_hi{};
	bool query_valid=false;
	static Cell cell(glm::vec3 p) {return {int(std::floor(p.x/4)),int(std::floor(p.y/4)),int(std::floor(p.z/4))};}
	template<class F> static void visit(Cell lo,Cell hi,F f) {
		auto [x0,y0,z0]=lo;auto [x1,y1,z1]=hi;
		for(int x=x0;x<=x1;++x) for(int y=y0;y<=y1;++y) for(int z=z0;z<=z1;++z) f(Cell{x,y,z});
	}
	void sync(const std::vector<const Solid_Collider*>& input) {
		bool same=input==items && worlds.size()==input.size();
		if(same) for(size_t i=0;i<input.size();++i) if(worlds[i]!=input[i]->world) {same=false;break;}
		if(same)return;
		items=input;worlds.clear();cells.clear();query_valid=false;
		for(size_t i=0;i<items.size();++i) {
			const auto& w=items[i]->world;worlds.push_back(w);
			const glm::vec3 r=hitbox_world_radius(w)+glm::vec3(0.001f),c(w[3]);
			visit(cell(c-r),cell(c+r),[&](Cell k){cells[k].push_back(i);});
		}
	}
	const std::vector<const Solid_Collider*>& query(const glm::mat4& body,glm::vec3 delta) {
		const glm::vec3 c(body[3]),r=hitbox_world_radius(body)+glm::vec3(0.001f);
		const Cell lo=cell(glm::min(c,c+delta)-r),hi=cell(glm::max(c,c+delta)+r);
		if(query_valid && lo==last_lo && hi==last_hi)return candidates;
		last_lo=lo;last_hi=hi;query_valid=true;candidates.clear();
		found.assign(items.size(),false);
		visit(lo,hi,[&](Cell k){auto it=cells.find(k);if(it!=cells.end()) for(auto i:it->second)found[i]=true;});
		// 원래 순서를 유지하여 겹침 해소의 순서가 달라지지 않게 한다.
		for(size_t i=0;i<items.size();++i)if(found[i])candidates.push_back(items[i]);
		return candidates;
	}
};

Ground_State find_support(ModelStore& models, Model_Ref body_hitbox,
	const std::vector<Model_Ref>& Supports) {
	Section_Timer timer{Perf_Section::Support};
	const glm::mat4 world = models.retrun_M(body_hitbox).value();
	const float bottom = world[3].y - hitbox_world_radius(world).y;
	constexpr float probe_distance = 0.01f;
	Ground_State ground;
	float closest = 1.0f;
	for (const Model_Ref support_ref : Supports) {
		const auto support_world=models.retrun_M(support_ref);
		if(!support_world)continue;
		const auto& collider=make_collider(models,support_ref);
		if (!swept_bounds_overlap(world,collider.world,glm::vec3(0,-0.01f,0))) continue;
        if (!has_platform_footprint(world, collider)) continue;
        const auto hit = sweep_collider(world, collider,
			glm::vec3(0.0f, -probe_distance, 0.0f));
		if (hit && hit->normal.y > 0.7f && hit->time <= closest) {
			ground = { true, support_ref, hit->normal,
				models.get_category(support_ref) == ModelCategory::rotating_bar };
			closest = hit->time;
		}
	}
	return ground;
}

bool resolve_frame_motion(ModelStore& model_store, Model_Ref body_ref, Model_Ref body_hitbox_ref,
	const std::vector<Model_Ref>& Obstacles, const std::vector<Model_Ref>& Obstacles_rotate,
	const std::vector<Model_Ref>& Supports,
	std::vector<Moving_Platform>& moving_platforms, float frame_delta,
	const glm::vec3& requested_move, float requested_yaw,
	const Ground_State& ground, Motion_Contacts& contacts) {
	Section_Timer timer{Perf_Section::Motion};
	contacts = {};
	struct RotatingHitbox {
		Model_Ref bar_ref;
		Model_Ref hitbox_ref;
		glm::mat4 world;
		glm::vec3 pivot;
		float yaw_delta = 0.0f;
	};
	static std::vector<glm::mat4> spike_hitboxes;
	spike_hitboxes.clear();
	for (const Model_Ref obstacle_ref : Obstacles) {
		const Model* obstacle = model_store.find_model(obstacle_ref);
		if (obstacle == nullptr) continue;
		for (const Model_Member child_id : obstacle->child_ids) {
			const Model_Ref hitbox_ref{ obstacle_ref.group_id, child_id };
			const Model* hitbox = model_store.find_model(hitbox_ref);
			if (hitbox && hitbox->model_type == Model_Type::HitboxCube) {
				spike_hitboxes.push_back(model_store.retrun_M(hitbox_ref).value());
			}
		}
	}

	static std::vector<RotatingHitbox> bars;
	bars.clear();
	for (const Model_Ref hitbox_ref : Obstacles_rotate) {
		const Model* hitbox = model_store.find_model(hitbox_ref);
		if (hitbox == nullptr || !hitbox->parent_id) continue;
		const Model_Ref bar_ref{ hitbox_ref.group_id, *hitbox->parent_id };
		const Model* bar = model_store.find_model(bar_ref);
		if (bar == nullptr) continue;
		const glm::mat4 world = model_store.retrun_M(hitbox_ref).value();
		const glm::vec3 pivot(bar->world_pose_M * glm::vec4(bar->world_pivot, 1.0f));
		bars.push_back({ bar_ref, hitbox_ref, world, pivot });
	}

	static std::vector<const Solid_Collider*> stationary_supports;
	stationary_supports.clear();
	stationary_supports.reserve(Supports.size());
	struct MovingHitbox {
		Moving_Platform* platform;
		Solid_Collider collider;
		glm::vec3 applied{ 0.0f };
	};
	static std::vector<MovingHitbox> movers;
	movers.clear();
	for (auto& platform : moving_platforms) {
		if (model_store.get_category(platform.model_ref) != ModelCategory::move_platform) continue;
		if (const auto world = model_store.retrun_M(platform.hitbox_ref))
			movers.push_back({ &platform, make_collider(model_store, platform.hitbox_ref) });
	}
	for (const Model_Ref support_ref : Supports) {
		const bool moving = std::any_of(movers.begin(), movers.end(), [&](const MovingHitbox& item) {
			return item.platform->hitbox_ref.group_id == support_ref.group_id
				&& item.platform->hitbox_ref.model_id == support_ref.model_id;
		});
		if (moving) continue;
		const bool rotating = std::any_of(Obstacles_rotate.begin(), Obstacles_rotate.end(),
			[&](Model_Ref ref) {
				return ref.group_id == support_ref.group_id && ref.model_id == support_ref.model_id;
			});
		if (rotating) continue; // 회전 지지체는 아래의 갱신된 bars 행렬로 검사한다.
		if (const auto world = model_store.retrun_M(support_ref)) {
			stationary_supports.push_back(&make_collider(model_store, support_ref));
		}
	}

	static Static_Collider_Grid static_grid;
	static_grid.sync(stationary_supports);
	glm::mat4 body_world = model_store.retrun_M(body_hitbox_ref).value();
	const glm::vec3 body_start(model_store.retrun_M(body_ref).value()[3]);
	glm::vec3 applied_move(0.0f);
	constexpr float skin = 0.0001f;
	const auto record_contact = [&](const glm::vec3& normal) {
		if (normal.y > 0.7f) contacts.floor = true;
		if (normal.y < -0.7f) contacts.ceiling = true;
	};
	const auto apply_delta = [&](const glm::vec3& movement) {
		for (const auto& spike : spike_hitboxes) {
			if (sweep_hitboxes(body_world, spike, movement)) return false;
		}
		applied_move += movement;
		body_world[3] += glm::vec4(movement, 0.0f);
		return true;
	};
	// 기존 겹침은 최소 침투 축으로 해소하고 보정 경로의 가시 충돌도 검사한다.
	const auto depenetrate = [&]() {
		for (int iteration = 0; iteration < 12; ++iteration) {
			bool corrected = false;
			const auto separate = [&](const Solid_Collider& obstacle) {
				const auto hit = sweep_collider(body_world, obstacle, glm::vec3(0.0f));
				if (!hit || hit->penetration_depth <= 1e-6f) return true;
				record_contact(hit->normal);
				corrected = true;
				return apply_delta(hit->normal * (hit->penetration_depth + skin));
			};
			for (const auto* support : static_grid.query(body_world,glm::vec3(0))) if (!separate(*support)) return false;
			for (const auto& bar : bars) if (!separate(Solid_Collider{bar.world})) return false;
			for (const auto& mover : movers) if (!separate(mover.collider)) return false;
			if (!corrected) break;
		}
		return true;
	};
	const auto try_move = [&](glm::vec3 remaining, const RotatingHitbox* pushing_bar = nullptr,
		const MovingHitbox* pushing_platform = nullptr) {
		for (int iteration = 0; iteration < 8 && glm::length(remaining) > 1e-7f; ++iteration) {
			std::optional<Sweep_Hit> nearest;
			const auto consider = [&](const Solid_Collider& obstacle) {
				const auto hit = sweep_collider(body_world, obstacle, remaining, true);
				if (hit && glm::dot(remaining, hit->normal) < -1e-8f
					&& (!nearest || hit->time < nearest->time)) nearest = hit;
			};
			for (const auto* support : static_grid.query(body_world,remaining)) consider(*support);
			for (const auto& bar : bars) if (&bar != pushing_bar) consider(Solid_Collider{bar.world});
			for (const auto& mover : movers) if (&mover != pushing_platform) consider(mover.collider);
			if (!nearest) return apply_delta(remaining);
			const float approach = -glm::dot(remaining, nearest->normal);
			const float fraction = std::max(0.0f, nearest->time - skin / approach);
			if (!apply_delta(remaining * fraction)) return false;
			record_contact(nearest->normal);
			remaining *= 1.0f - fraction;
			remaining -= nearest->normal * std::min(0.0f, glm::dot(remaining, nearest->normal));
		}
		return true;
	};

	// 이동과 막대의 회전을 같은 시간 구간으로 나눠 후보 자세를 검사한다.
	float step_count = std::max(glm::length(requested_move) / 0.1f, std::abs(requested_yaw) / 0.5f);
	for (const auto& mover : movers)
		step_count = std::max(step_count, mover.platform->speed * frame_delta / 0.05f);
	const int steps = std::max(1, static_cast<int>(std::ceil(step_count)));
	const glm::vec3 step_move = requested_move / static_cast<float>(steps);
	const float step_yaw = requested_yaw / static_cast<float>(steps);
	const glm::vec3 y_axis(0.0f, 1.0f, 0.0f);
	const glm::quat turn = glm::angleAxis(glm::radians(step_yaw), y_axis);
	const glm::mat4 rotation = glm::mat4_cast(turn);
	bool survived = true;

	for (int step = 0; step < steps && survived; ++step) {
		if (!depenetrate()) {
			survived = false;
			break;
		}
		for (auto& mover : movers) {
			auto next = *mover.platform;
			const auto segments = advance_platform(next, frame_delta / static_cast<float>(steps));
			for (const glm::vec3& delta : segments) {
				const auto support = sweep_collider(body_world, mover.collider, glm::vec3(0.0f, -0.01f, 0.0f));
				const bool carried = requested_move.y <= 0.0f && support && support->normal.y > 0.99f && has_platform_footprint(body_world, mover.collider);
				const auto impact = sweep_collider(body_world, mover.collider, -delta, true);
				glm::vec3 push(0.0f);
				if (carried) push = delta;
				else if (impact && glm::dot(delta, impact->normal) > 0.0f) {
					push = impact->normal * (glm::dot(delta, impact->normal) * (1.0f - impact->time) + skin);
					record_contact(impact->normal);
				}
				mover.collider.translate(delta);
				mover.applied += delta;
				if (!try_move(push, nullptr, &mover) || !depenetrate()) survived = false;
			}
			*mover.platform = next;
			if (!survived) break;
		}
		if (!survived) break;
		for (auto& bar : bars) {
			if (step_yaw == 0.0f) break;
			if (model_store.get_category(bar.hitbox_ref) != ModelCategory::rotating_bar) continue;
			// find_support()가 선택한 윗면 지지를 회전 이동에도 사용한다.
			// 점프 시 ground는 비워지며, 발판을 벗어나면 구간별 탐색이 실패한다.
			bool supported_by_bar = ground.grounded && ground.rotating_support && ground.support_ref
				&& ground.support_ref->group_id == bar.hitbox_ref.group_id
				&& ground.support_ref->model_id == bar.hitbox_ref.model_id;
			if (supported_by_bar) {
				const auto support = sweep_hitboxes(body_world, bar.world,
					glm::vec3(0.0f, -0.01f, 0.0f));
				supported_by_bar = support && support->normal.y > 0.7f;
			}
			const glm::mat4 turn_about_pivot = glm::translate(glm::mat4(1.0f), bar.pivot)
				* rotation * glm::translate(glm::mat4(1.0f), -bar.pivot);
			bar.world = turn_about_pivot * bar.world;
			bar.yaw_delta += step_yaw;
			if (!supported_by_bar && !sweep_hitboxes(body_world, bar.world, glm::vec3(0.0f))) continue;

			glm::vec3 offset = body_start + applied_move - bar.pivot;
			offset.y = 0.0f;
			if (!try_move(turn * offset - offset, &bar)) {
				survived = false;
				break;
			}
		}
		// 회전으로 생긴 겹침을 해소한 뒤 수평·수직 이동을 함께 검사한다.
		if (survived) survived = depenetrate() && try_move(step_move) && depenetrate();
	}

	for (const auto& mover : movers) model_store.move(mover.platform->model_ref, mover.applied);
	for (const auto& bar : bars) {
		if (bar.yaw_delta == 0.0f) continue;
		const float yaw = model_store.get_transe_info(bar.bar_ref).rotation.y;
		const float target = std::fmod(yaw + bar.yaw_delta, 360.0f);
		model_store.rotate(bar.bar_ref, y_axis * (target - yaw));
	}
	if (survived && applied_move != glm::vec3(0.0f)) {
		model_store.move(body_ref, applied_move);
	}
	return survived;
}

void animation(GLFWwindow* window, ModelStore& model_store, const Model_Refs& model_refs,
	Animation_Flags& animation_on, Animation_State& state, double now, double frame_delta,
	glm::vec3& requested_move);

void rotate_whit_mouse(GLFWwindow* window, ModelStore& model_store, Model_Ref head_ref,
	Model_Ref body_ref, std::optional<Mouse_Pos>& previous_pos) {
	if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT)) {
		previous_pos.reset();
		return;
	}

	Mouse_Pos current_pos{};
	glfwGetCursorPos(window, &current_pos.mx, &current_pos.my);
	if (previous_pos) {
		const double dx = current_pos.mx - previous_pos->mx;
		const double dy = current_pos.my - previous_pos->my;
		constexpr double degrees_per_pixel = 0.25;
		if (dx != 0.0 || dy != 0.0) {
			const glm::vec3 head_rotation = model_store.get_transe_info(head_ref).rotation;
			const float target_pitch = head_rotation.x - static_cast<float>(dy * degrees_per_pixel);
			const float target_yaw = head_rotation.y - static_cast<float>(dx * degrees_per_pixel);
			const float head_pitch = std::clamp(target_pitch, -90.0f, 90.0f);
			const float head_yaw = std::clamp(target_yaw, -30.0f, 30.0f);
			const float body_yaw_delta = target_yaw - head_yaw;

			if (head_pitch != head_rotation.x || head_yaw != head_rotation.y) {
				model_store.rotate(head_ref, glm::vec3(
					head_pitch - head_rotation.x, head_yaw - head_rotation.y, 0.0f));
			}
			if (body_yaw_delta != 0.0f) {
				model_store.rotate(body_ref, glm::vec3(0.0f, body_yaw_delta, 0.0f));
			}
		}
	}
	previous_pos = current_pos;
}

struct Clear_Event {
	bool started=false, active=false;
	double elapsed=0;
	Camera_Id previous_camera{};
	glm::vec3 panel_start{0};
};

void clear_event(Clear_Event& state, ModelStore& models, const Model_Refs& refs,
	CameraStore& cameras, const Camera_Refs& camera_refs, Camera_Id player_camera,
	std::vector<Model_Ref>& supports) {
	if (state.started) return;
	state.started=state.active=true; state.elapsed=0;
	state.previous_camera=player_camera;
	state.panel_start=models.get_transe_info(refs.at("door_panel").value()).translate;
	const auto hit=refs.at("door_panel_hitbox").value();
	supports.erase(std::remove_if(supports.begin(),supports.end(),[&](Model_Ref r){
		return r.group_id==hit.group_id && r.model_id==hit.model_id;
	}),supports.end());
	cameras.select_camera(camera_refs.at("clear_camera").value());
}

bool update_clear_event(Clear_Event& state, ModelStore& models, const Model_Refs& refs,
	CameraStore& cameras, double dt) {
	if (!state.active) return false;
	state.elapsed=std::min(3.0,state.elapsed+std::max(0.0,dt));
	const float progress=static_cast<float>(state.elapsed/3.0);
	const auto panel=refs.at("door_panel").value();
	models.translate(panel,MoveMode::Absolute,state.panel_start+glm::vec3(0,-2.35f*progress,0));
	if (state.elapsed<3.0) return false;
	models.find_model(panel)->is_on=false;
	models.find_model(refs.at("door_panel_hitbox").value())->is_on=false;
	cameras.select_camera(state.previous_camera);
	state.active=false;
	return true;
}

int main() {
	int get_crystal{ 0 };
	std::array<bool,3> crystal_collected{};
	Window_size win_size{ 1600,900 };
	Base_models base;
	ModelStore model_sotre;
	CameraStore camera_store;
	if (!glfwInit()) {
		std::cerr << "GLFW 초기화 실패\n";
		return 1;
	}
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	GLFWwindow* window = glfwCreateWindow(win_size.width, win_size.height, "cube.obj", nullptr, nullptr);
	if (!window) {
		glfwTerminate();
		std::cerr << "OpenGL 창 생성 실패\n";
		return 1;
	}
	glfwMakeContextCurrent(window);
	glfwSwapInterval(1); // 성능 측정: 화면 동기화 대기 해제
	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK) {
		glfwDestroyWindow(window);
		glfwTerminate();
		std::cerr << "GLEW 초기화 실패\n";
		return 1;
	}
	while (glGetError() != GL_NO_ERROR) {} // GLEW 초기화로 남은 오류만 정리합니다.
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	try {
		glEnable(GL_DEPTH_TEST); // PDF 설명의 깊이 검사: 가까운 면이 뒤쪽 면보다 앞에 보이게 합니다.
		glEnable(GL_CULL_FACE);
		glCullFace(GL_BACK);
		glFrontFace(GL_CCW);
		glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
		shaderProgramID = make_shaderProgram();
		if (!read_obj_file("axis.txt", base, Model_Type::Axis)) return 1;
		//        if (!read_obj_file("axis_color.txt", base,Cube)) return 1;
		if (!read_obj_file("cube.obj", base, Model_Type::Cube)) return 1;
		if (!read_obj_file("line.txt", base, Model_Type::Line)) return 1;
		if (!read_obj_file("hitbox_cube.obj", base, Model_Type::HitboxCube)) return 1;
		if (!read_obj_file("plane.txt", base, Model_Type::Plane)) return 1;
		if (!read_obj_file("spike.obj", base, Model_Type::Spike)) return 1;
		if (!read_obj_file("crystal.obj", base, Model_Type::Crystal)) return 1;
		if (!read_obj_file("platform.obj", base, Model_Type::Platform)) return 1;
		InitBuffer(base);


		Model_Refs model_refs;
		Camera_Refs camera_refs;
		std::vector<Model_Ref> Obstacles;
		std::vector<Model_Ref> Obstacles_rotate;
		std::vector<Model_Ref> Supports;
		std::vector<Moving_Platform> moving_platforms;
		Animation_Flags animation_on{
			{ "move", false },
			{ "size", false },
			{ "jump", false },
			{ "rotating_bar", true },
			{ "mouse_rotate", true }
		};
		if (!make_model(base, model_sotre, model_refs, Obstacles, Obstacles_rotate, Supports, moving_platforms)
			|| !add_camera(camera_store, camera_refs, model_refs)) {
			throw std::runtime_error("모델 또는 카메라 초기화 실패");
		}
		const double animation_start = glfwGetTime();
		Animation_State animation_state{ animation_start, animation_start, 0.0, std::nullopt };
		Key_Callback_State key_state{ model_sotre, model_refs, animation_on, animation_state };
		glfwSetWindowUserPointer(window, &key_state);
		glfwSetKeyCallback(window, key_callback);
		const Model_Ref body_ref = model_refs.at("body").value();
		const Model_Ref hitbox_ref = model_refs.at("body_hitbox").value();
		Camera_Id player_camera=camera_refs.at("perspective_camera").value();
		Clear_Event clear_state;
		prepare_platform_geometry(base);
		double simulation_time=animation_start;

		while (!glfwWindowShouldClose(window)) {
			Frame_Profiler frame_profiler; // 화면 교환 대기를 포함한 프레임 경과 시간
			glfwGetFramebufferSize(window, &win_size.width, &win_size.height);
			animation_on.at("move") = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS
				|| glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS
				|| glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS
				|| glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS;
			const double now = glfwGetTime();
			const double frame_delta = now - animation_state.last_frame_time;
			animation_state.last_frame_time = now;
			if (clear_state.active) {
				if (update_clear_event(clear_state, model_sotre, model_refs, camera_store, frame_delta)) {
					key_state.event_active=false;
					animation_state.previous_mouse_pos.reset();
				}
				model_sotre.update_dirty_world_matrices(std::nullopt);
				drawScene(win_size.width,win_size.height,model_sotre,camera_store,win_size);
				swap_frame(window); glfwPollEvents(); continue;
			}
			if (std::exchange(key_state.switch_camera,false)) {
				player_camera=player_camera==camera_refs.at("perspective_camera").value()
					? camera_refs.at("thrid_perspective_camera").value() : camera_refs.at("perspective_camera").value();
				camera_store.select_camera(player_camera);
			}
			simulation_time += frame_delta;
			glm::vec3 requested_move(0.0f);
			animation(window, model_sotre, model_refs, animation_on,
				animation_state, simulation_time, frame_delta, requested_move);

			animation_state.ground = {};
			if (animation_state.vertical_velocity <= 0.0f) {
				animation_state.ground = find_support(model_sotre, hitbox_ref, Supports);
			}
			constexpr float gravity = 9.81f;
			const float jump_power = 2.0f;
			if (animation_state.ground.grounded) animation_state.vertical_velocity = 0.0f;
			if (std::exchange(animation_state.jump_requested, false) && animation_state.ground.grounded) {
				animation_state.vertical_velocity = std::sqrt(2.0f * gravity * jump_power);
				animation_state.ground = {};
				animation_on.at("jump") = true;
			}
			const float dt = static_cast<float>(frame_delta);
			requested_move.y += animation_state.vertical_velocity * dt - 0.5f * gravity * dt * dt;
			animation_state.vertical_velocity -= gravity * dt;

			constexpr float bar_yaw_speed = 300.0f;
			const float requested_yaw = animation_on.at("rotating_bar")
				? bar_yaw_speed * static_cast<float>(frame_delta) : 0.0f;
			Motion_Contacts contacts;
			if (!resolve_frame_motion(model_sotre, body_ref, hitbox_ref, Obstacles, Obstacles_rotate, Supports,
				moving_platforms, dt,
				requested_move, requested_yaw, animation_state.ground, contacts) || model_sotre.retrun_M(body_ref).value()[3].y <= -10.0f) {
				game_over(model_sotre, body_ref);
				animation_on.at("jump") = false;
				animation_state.vertical_velocity = 0.0f;
				animation_state.ground = {};
				animation_state.jump_requested = false;
			}
			else {
				if ((contacts.floor && animation_state.vertical_velocity < 0.0f)
					|| (contacts.ceiling && animation_state.vertical_velocity > 0.0f))
					animation_state.vertical_velocity = 0.0f;
				animation_state.ground = {};
				if (animation_state.vertical_velocity <= 0.0f) {
					animation_state.ground = find_support(model_sotre, hitbox_ref, Supports);
				}
				if (animation_state.ground.grounded) {
					animation_state.vertical_velocity = 0.0f;
					animation_on.at("jump") = false;
				}
			}
			model_sotre.update_dirty_world_matrices(std::nullopt);
			for (int i=0;i<3;++i) {
				const std::string name="crystal_"+std::to_string(i);
				const auto ref=model_refs.at(name).value(), hit=model_refs.at(name+"_hitbox").value();
				if (!crystal_collected[i] && sweep_hitboxes(model_sotre.retrun_M(hitbox_ref).value(),
					model_sotre.retrun_M(hit).value(),glm::vec3(0))) {
					crystal_collected[i]=true; ++get_crystal;
					model_sotre.find_model(ref)->is_on=false;
					model_sotre.find_model(hit)->is_on=false;
				}
			}
			if (get_crystal>=3 && !clear_state.started) {
				clear_event(clear_state,model_sotre,model_refs,camera_store,camera_refs,player_camera,Supports);
				key_state.event_active=true;
				key_state.switch_camera=false;
				animation_state.jump_requested=false;
			}

			drawScene(win_size.width, win_size.height, model_sotre, camera_store, win_size);
			swap_frame(window);
			glfwPollEvents();
		}
		glDeleteBuffers(1, &instance_buffer);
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

bool make_model(const Base_models& bases, ModelStore& model_store, Model_Refs& model_refs,
	std::vector<Model_Ref>& Obstacles, std::vector<Model_Ref>& Obstacles_rotate,
	std::vector<Model_Ref>& Supports, std::vector<Moving_Platform>& moving_platforms) {
	const auto create_triangle_model = [&](const std::string& name, Model_Type type,
		const glm::vec3& color, ModelCategory category, const glm::vec3& world_axis,
		const glm::vec3& size, const glm::vec3& parent_anchor_pos,
		std::optional<Model_Ref> parent) -> std::optional<Model_Ref> {
		ModelCreateInfo info{
			type,
			Draw_Type::Triangles,		//고정값
			color,						//모델의 색상
			category,					//그룹의 카테고리
			glm::vec3(0.0f),			// local_axis
			world_axis,					//좌표계에서의 pivot
			size,						//size변형
			parent_anchor_pos			//부모의 로컬좌표계에서 어느 좌표에 붙을지
		};

		return model_refs.insert_or_assign(name, model_store.create_model(bases, info, parent)).first->second;
		};

	const auto create_line = [&](const std::string& name, const glm::vec3& color,const ModelCategory category, const glm::vec3& world_axis, const glm::vec3& size, const glm::vec3& parent_anchor_pos, std::optional<Model_Ref> parent)		-> std::optional<Model_Ref> {
		ModelCreateInfo info{
			Model_Type::Line,			//고정값
			Draw_Type::Lines,			//고정값
			color,						//모델의 색상
			category,					//그룹의 카테고리
			glm::vec3(0.0f),			// local_axis
			world_axis,					//좌표계에서의 pivot
			size,						//size변형
			parent_anchor_pos			//부모의 로컬좌표계에서 어느 좌표에 붙을지
		};

		return model_refs.insert_or_assign(name, model_store.create_model(bases, info, parent)).first->second;
		};
	const auto create_hitbox = [&](const std::string& name, Model_Ref parent,
		std::optional<glm::vec3> size = std::nullopt) -> std::optional<Model_Ref> {
		glm::vec3 center(0.0f);
		glm::vec3 hitbox_size = size.value_or(glm::vec3(1.0f));
		// 부모와 자식의 범위는 생성 시에만 계산한다.
		if (!size) {
			const Model* body = model_store.find_model(parent);
			if (body == nullptr) return std::nullopt;
			const float infinity = std::numeric_limits<float>::infinity();
			glm::vec3 min_pos(infinity);
			glm::vec3 max_pos(-infinity);
	
			// 몸통의 자세 좌표계에서 범위를 구하므로 몸통 스케일이 0이어도 역행렬이 필요 없다.
			const auto collect_bounds = [&](const auto& collect, const Model& model, const glm::mat4& body_from_pose) -> void {
				const auto base = std::find_if(bases.base_info.begin(), bases.base_info.end(),
					[&](const Base_model& item) { return item.model_type == model.model_type; });
				if (base != bases.base_info.end()) {
					const glm::mat4 body_from_mesh = body_from_pose * model.local_M;
					const size_t end = base->model_offset_list + base->model_ebo_size;
					for (size_t i = base->model_offset_list; i < end; ++i) {
						const glm::vec3& vertex = bases.vbo_buffer[bases.ebo_buffer[i]];
						const glm::vec3 point(body_from_mesh * glm::vec4(vertex, 1.0f));
						min_pos = glm::min(min_pos, point);
						max_pos = glm::max(max_pos, point);
					}
				}
	
				for (Model_Member child_id : model.child_ids) {
					Model* child = model_store.find_model(Model_Ref{ parent.group_id, child_id });
					if (child == nullptr || child->model_type == Model_Type::HitboxCube) continue;
	
					glm::quat local_rotation;
					const glm::mat4 offset = glm::translate(glm::mat4(1.0f), child->pivot_offset);
					const glm::mat4 child_pose = model_store.make_pose(*child, local_rotation);
					collect(collect, *child, body_from_pose * offset * child_pose);
				}
			};
			collect_bounds(collect_bounds, *body, glm::mat4(1.0f));
			if (min_pos.x == infinity) return std::nullopt;
	
			center = (min_pos + max_pos) * 0.5f;
			hitbox_size = max_pos - min_pos;
		}
		const ModelCreateInfo info{
			Model_Type::HitboxCube,
			Draw_Type::Lines,
			glm::vec3(0.0f),
			ModelCategory::object, // 부모가 있으므로 기존 그룹에 속한다.
			glm::vec3(0.0f),
			glm::vec3(0.0f),
			hitbox_size,
			center
		};
		const auto ref = model_store.create_model(bases, info, parent);
		model_refs.insert_or_assign(name, ref);
		if (ref) {
			model_store.find_model(*ref)->is_on = true;
		}
		return ref;
	};

	// 루트: 몸통
	const auto body_ref = create_triangle_model(
		"body",
		Model_Type::Cube,
		glm::vec3(1.0, 1.0, 0.0),
		ModelCategory::player,
		glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3(2.0f, 3.0f, 1.0f),
		glm::vec3(0.0f, 0.0f, 0.0f),
		std::nullopt);

	if (!body_ref) return false;
	// 자식: 왼팔, 오른팔
	const auto left_arm_ref = create_triangle_model(
		"left_arm",
		Model_Type::Cube,
		glm::vec3(0.0, 1.0, 0.0),
		ModelCategory::player,
		glm::vec3(0.5f, 0.5f, 0.0f),
		glm::vec3(1.0f, 3.0f, 1.0f),
		glm::vec3(-1.0f, 1.5f, 0.0f),
		body_ref);
	if (!left_arm_ref) return false;

	const auto right_arm_ref = create_triangle_model(
		"right_arm",
		Model_Type::Cube,
		glm::vec3(0.0, 1.0, 0.0),
		ModelCategory::player,
		glm::vec3(-0.5f, 0.5f, 0.0f),
		glm::vec3(1.0f, 3.0f, 1.0f),
		glm::vec3(1.0f, 1.5f, 0.0f),
		body_ref);
	if (!right_arm_ref) return false;

	// 자식: 왼다리, 오른다리
	const auto left_leg_ref = create_triangle_model(
		"left_leg",
		Model_Type::Cube,
		glm::vec3(0.0, 1.0, 0.0),
		ModelCategory::player,
		glm::vec3(0.0f, 0.5f, 0.0f),
		glm::vec3(1.0f, 3.0f, 1.0f),
		glm::vec3(-0.5f, -1.5f, 0.0f),
		body_ref);
	if (!left_leg_ref) return false;

	const auto right_leg_ref = create_triangle_model(
		"right_leg",
		Model_Type::Cube,
		glm::vec3(1.0, 0.0, 1.0),
		ModelCategory::player,
		glm::vec3(0.0f, 0.5f, 0.0f),
		glm::vec3(1.0f, 3.0f, 1.0f),
		glm::vec3(0.5f, -1.5f, 0.0f),
		body_ref);
	if (!right_leg_ref) return false;

	// 자식: 머리
	const auto head_ref = create_triangle_model(
		"head",
		Model_Type::Cube,
		glm::vec3(1.0, 1.0, 1.0),
		ModelCategory::player,
		glm::vec3(0.0f, -0.5f, 0.0f),
		glm::vec3(1.0f, 1.0f, 1.0f),
		glm::vec3(0.0f, 1.5f, 0.0f),
		body_ref);
	if (!head_ref) return false;

	const auto hitbox_ref = create_hitbox("body_hitbox", *body_ref);
	if (!hitbox_ref) return false;

	const auto head_perspective_ref = create_line(
		"head_perspective",
		glm::vec3(0.0, 0.0, 1.0),
		ModelCategory::player,
		glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3(1.0f, 1.0f, 1.0f),
		glm::vec3(0.0f, 0.0f, -0.5f),
		head_ref);
	if (!head_perspective_ref) return false;


	const glm::vec3 current_scale = model_store.get_transe_info(*body_ref).scale;
	model_store.resize(*body_ref, -current_scale+glm::vec3(0.3f, 0.3f, 0.3f));



	// Blender map: (x,y,z) -> (x,z,-y). Endpoint markers are not rendered.
	model_store.translate(*body_ref, MoveMode::Absolute, glm::vec3(0,2,0));
	{
		const auto ref = create_triangle_model("pplatform", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(2.00000000f,1.00000000f,2.00000000f), glm::vec3(0.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.001", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(2.00000000f,1.00000000f,2.00000000f), glm::vec3(0.00000000f,2.00000000f,16.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.001_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.002", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(0.06021833f,0.59395730f,5.77755117f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.002_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.003", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(0.06021833f,1.59395730f,9.77755165f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.003_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.004", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(11.00000000f,9.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.004_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.005(move to childe)", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::move_platform, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(6.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.005(move to childe)_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
		moving_platforms.push_back({*ref,*hit,glm::vec3(6.00000000f,0.00000000f,-0.00000000f),glm::vec3(6.00000000f,8.71280956f,-0.00000000f),2.0f});
	}
	{
		const auto ref = create_triangle_model("pplatform.007", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(2.00000000f,1.00000000f,2.00000000f), glm::vec3(1.00000000f,4.00000000f,33.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.007_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.008", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(1.06021833f,2.59395742f,22.77755165f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.008_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.009", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(1.06021833f,3.59395742f,26.77755165f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.009_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.010", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(1.06021833f,1.59395742f,40.77754974f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.010_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.010(move to childe)", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::move_platform, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(32.00000000f,9.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.010(move to childe)_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
		moving_platforms.push_back({*ref,*hit,glm::vec3(32.00000000f,9.00000000f,-0.00000000f),glm::vec3(16.00000000f,9.00000000f,-0.00000000f),2.0f});
	}
	{
		const auto ref = create_triangle_model("pplatform.011", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(1.06021833f,1.59395742f,45.77754974f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.011_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.012", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(1.06021833f,1.59395742f,50.77754974f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.012_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.013", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-7.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.013_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.014", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-17.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.014_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.015", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-12.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.015_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.016", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-0.10062456f,0.00000000f,-6.98967171f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.016_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.017", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-0.10062456f,0.00000000f,-12.04950333f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.017_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.018", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(-0.10062456f,0.00000000f,-16.64146423f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.018_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("pplatform.019", Model_Type::Platform, glm::vec3(0.45f,0.65f,0.3f), ModelCategory::object, glm::vec3(0), glm::vec3(1.00000000f,1.00000000f,1.00000000f), glm::vec3(32.00000000f,0.56629992f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		const auto hit = create_hitbox("pplatform.019_hitbox", *ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}
	{
		const auto ref = create_triangle_model("spike_0", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-7.00000000f,0.00000000f,-0.00000000f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_0_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("spike_1", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-8.29484081f,0.00000000f,0.54562682f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_1_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("spike_2", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-8.29484081f,0.00000000f,-0.45437318f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_2_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("spike_3", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-13.29484081f,0.00000000f,-0.75579602f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_3_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("spike_4", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-13.29484081f,0.00000000f,0.54562682f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_4_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("spike_5", Model_Type::Spike, glm::vec3(0.8f,0.2f,0.15f), ModelCategory::object, glm::vec3(0), glm::vec3(1), glm::vec3(-11.07277870f,0.00000000f,-0.45437318f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("spike_5_hitbox",*ref)) return false;
		Obstacles.push_back(*ref);
	}
	{
		const auto ref = create_triangle_model("crystal_0", Model_Type::Crystal, glm::vec3(0.1f,0.9f,1), ModelCategory::object, glm::vec3(0), glm::vec3(0.25f,0.5f,0.25f), glm::vec3(0.93856090f,2.18660045f,50.97828674f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("crystal_0_hitbox",*ref)) return false;
	}
	{
		const auto ref = create_triangle_model("crystal_1", Model_Type::Crystal, glm::vec3(0.1f,0.9f,1), ModelCategory::object, glm::vec3(0), glm::vec3(0.25f,0.5f,0.25f), glm::vec3(-18.05420113f,0.80683839f,-0.17088175f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("crystal_1_hitbox",*ref)) return false;
	}
	{
		const auto ref = create_triangle_model("crystal_2", Model_Type::Crystal, glm::vec3(0.1f,0.9f,1), ModelCategory::object, glm::vec3(0), glm::vec3(0.25f,0.5f,0.25f), glm::vec3(33.03208923f,1.07952869f,-0.17088175f), std::nullopt);
		if (!ref) return false;
		if (!create_hitbox("crystal_2_hitbox",*ref)) return false;
	}
	{
		const auto root = create_triangle_model("bar_root_0",Model_Type::Cube,glm::vec3(0.25f,0.3f,0.4f),ModelCategory::rotating_bar,glm::vec3(0,-0.5f,0),glm::vec3(0.5f,1,0.5f),glm::vec3(-0.01118755f,2.08805323f,16.43478584f),std::nullopt);
		if (!root) return false;
		for (int side=0; side<2; ++side) {
			const std::string name="bar_0_" + std::to_string(side);
			const auto bar=create_triangle_model(name,Model_Type::Cube,glm::vec3(0.9f,0.45f,0.1f),ModelCategory::rotating_bar,glm::vec3(0,0,side ? 0.5f : -0.5f),glm::vec3(0.125f,0.125f,5),glm::vec3(0,0.21875f,0),root);
			if (!bar) return false;
			const auto hit=create_hitbox(name+"_hitbox",*bar);
			if (!hit) return false;
			Obstacles_rotate.push_back(*hit); Supports.push_back(*hit);
		}
	}
	{
		const auto root = create_triangle_model("bar_root_1",Model_Type::Cube,glm::vec3(0.25f,0.3f,0.4f),ModelCategory::rotating_bar,glm::vec3(0,-0.5f,0),glm::vec3(0.5f,1,0.5f),glm::vec3(0.98881245f,4.08805323f,33.43478394f),std::nullopt);
		if (!root) return false;
		for (int side=0; side<2; ++side) {
			const std::string name="bar_1_" + std::to_string(side);
			const auto bar=create_triangle_model(name,Model_Type::Cube,glm::vec3(0.9f,0.45f,0.1f),ModelCategory::rotating_bar,glm::vec3(0,0,side ? 0.5f : -0.5f),glm::vec3(0.125f,0.125f,5),glm::vec3(0,0.21875f,0),root);
			if (!bar) return false;
			const auto hit=create_hitbox(name+"_hitbox",*bar);
			if (!hit) return false;
			Obstacles_rotate.push_back(*hit); Supports.push_back(*hit);
		}
	}
	const glm::vec3 door_base(-0.1006246f,0,-16.6414642f);
	const auto door_root=create_triangle_model("door_root",Model_Type::Cube,glm::vec3(0.3f),ModelCategory::object,glm::vec3(0),glm::vec3(1.9166667f,0.1916667f,0.1916667f),door_base+glm::vec3(0,2.3958333f,0),std::nullopt);
	if (!door_root) return false;
	const auto top_hit=create_hitbox("door_root_hitbox",*door_root);
	if (!top_hit) return false;
	Supports.push_back(*top_hit);
	for (int part=0;part<3;++part) {
		const std::string name=part==0 ? "door_panel" : "door_side_"+std::to_string(part);
		const glm::vec3 size=part==0 ? glm::vec3(1.5333333f,2.3f,0.1916667f) : glm::vec3(0.1916667f,2.3f,0.1916667f);
		const glm::vec3 anchor(part==0 ? 0.0f : (part==1 ? -0.8625f : 0.8625f),-1.2458333f,0);
		const auto ref=create_triangle_model(name,Model_Type::Cube,glm::vec3(0.5f,0.3f,0.15f),ModelCategory::object,glm::vec3(0),size,anchor,door_root);
		if (!ref) return false;
		const auto hit=create_hitbox(name+"_hitbox",*ref);
		if (!hit) return false;
		Supports.push_back(*hit);
	}

	return true;
}

bool add_camera(CameraStore& camera_store, Camera_Refs& camera_refs, const Model_Refs& model_refs) {
	const auto create_camera = [&](const std::string& name, const Camera_Projection_Type& projection_type, const Camera_Attachment_Type attachment_type, const float look_distance, float fov, float near, float far,
		std::optional<Camera_Parent_Attachment> parent_info)		-> std::optional<Camera_Id> {
		Camera_Create_Info info{
			projection_type,			//고정값
			attachment_type,
			look_distance,
			fov,
			near,
			far
		};

		return camera_refs.insert_or_assign(name, camera_store.create_camera(info, parent_info)).first->second;
		};

	const auto add_active = [&](Camera_Id id, float x, float y, float width, float height)		-> bool {
		Camera_viewport info{ x,y,width,height };
		return camera_store.add_active(id, info);
		};

	const auto world_camera = create_camera(
		"world_camera",
		Camera_Projection_Type::Perspective,
		Camera_Attachment_Type::At,
		glm::length(glm::vec3(10.0f, 10.0f, 10.0f)),
		glm::radians( 45.0f),
		0.1f,
		100.0f,
		std::optional<Camera_Parent_Attachment>{std::nullopt}
		);
	if (!world_camera) return false;
	glm::vec3 transe = glm::vec3{ 5.0f,5.0f,5.0f } - camera_store.get_transform_info(*world_camera).translate;
	glm::vec3 rotate = glm::vec3{ -45.0f, 35.26439f, 30.0f } - camera_store.get_transform_info(*world_camera).rotation;
	camera_store.camera_move(*world_camera, transe);
	camera_store.camera_rotate(*world_camera, rotate);

	const Camera_Parent_Attachment head_attachment{
		model_refs.at("head").value(),
		glm::vec3(0.0f, 0.0f, -0.5f),
		glm::vec3(0.0f),
		true
	};

	const auto perspective_camera = create_camera(
		"perspective_camera",
		Camera_Projection_Type::Perspective,
		Camera_Attachment_Type::Eye,
		10.0f,
		glm::radians(45.0f),
		0.1f,
		100.0f,
		head_attachment);
	if (!perspective_camera) return false;


	const auto thrid_perspective_camera = create_camera(
		"thrid_perspective_camera",
		Camera_Projection_Type::Perspective,
		Camera_Attachment_Type::At,
		10.0f,
		glm::radians(45.0f),
		0.1f,
		100.0f,
		head_attachment);
	if (!thrid_perspective_camera) return false;


	camera_store.camera_rotate(*thrid_perspective_camera, glm::vec3(-45, 0, 0));

	const auto event_camera=create_camera("clear_camera",Camera_Projection_Type::Perspective,
		Camera_Attachment_Type::Eye,10.0f,glm::radians(45.0f),0.1f,100.0f,std::nullopt);
	if (!event_camera) return false;
	camera_store.camera_move(*event_camera,glm::vec3(-0.1006246f,1.2458333f,-10.6414642f)
		-camera_store.get_transform_info(*event_camera).translate);
	camera_store.camera_rotate(*event_camera,-camera_store.get_transform_info(*event_camera).rotation);
	camera_store.select_camera(*perspective_camera);
	return true;
}

glm::vec3 animation_walk(ModelStore& modelstore, const Model_Refs& model_refs, float elapsed, float frame_delta) {
	const Model_Ref ref_r = model_refs.at("left_leg").value();
	const Model_Ref ref_l = model_refs.at("right_leg").value();
	const Model_Ref head_ref = model_refs.at("head").value();
	const Model_Ref body_ref = model_refs.at("body").value();

	constexpr float walk_angle_max = 30.0f;	//다리의 최대 각도
	constexpr float walk_leg_speed = 2.0f;  //틱당 다리각도의 변하는 정도
	const float target_angle = walk_angle_max * std::sin(walk_leg_speed * elapsed);
	const float left_now = modelstore.get_transe_info(ref_l).rotation.x;
	const float right_now = modelstore.get_transe_info(ref_r).rotation.x;
	modelstore.rotate(ref_l, glm::vec3(-target_angle - left_now, 0.0f, 0.0f));
	modelstore.rotate(ref_r, glm::vec3(target_angle - right_now, 0.0f, 0.0f));
	
	const Model* head = modelstore.find_model(head_ref);
	if (head == nullptr) return glm::vec3(0.0f);

	constexpr float max_body_yaw_per_tick = 10.0f;
	const float body_yaw_delta = std::clamp(head->transform.rotation.y,
		-max_body_yaw_per_tick, max_body_yaw_per_tick);
	if (body_yaw_delta != 0.0f) {
		const glm::vec3 yaw_delta(0.0f, body_yaw_delta, 0.0f);
		modelstore.rotate(body_ref, yaw_delta);
		modelstore.rotate(head_ref, -yaw_delta);
	}

	modelstore.update_dirty_world_matrices(head_ref);
	glm::vec3 forward = head->world_R * glm::vec3(0.0f, 0.0f, -1.0f);
	forward.y = 0.0f;
	const float horizontal_length = glm::length(forward)*0.5f;
	if (horizontal_length > 0.0001f) {
		return forward * (frame_delta / horizontal_length);
	}

	// 시선이 수직이면 몸통과 머리의 Y축 각도로 전진 방향을 정한다.
	const float yaw = modelstore.get_transe_info(body_ref).rotation.y + head->transform.rotation.y;
	const glm::quat turn = glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
	return turn * glm::vec3(0.0f, 0.0f, -frame_delta);
}


void aniamrion_size(ModelStore& modelstore, Model_Ref ref, const double& time_offset) {
	double now = glfwGetTime();
	float deltatime = static_cast<float>(now - time_offset);
	constexpr float walk_angle_max = 3.0f;	//다리의 최대 각도
	constexpr float walk_leg_speed = 2.0f;  //틱당 다리각도의 변하는 정도
	const float target_angle = walk_angle_max * std::sin(walk_leg_speed * deltatime);	//시간당 위치해야 할 다리의 각도 계산
	const glm::vec3 body_now = modelstore.get_transe_info(ref).scale;

	glm::vec3 nowl(target_angle, target_angle, target_angle);
	modelstore.resize(ref, nowl - body_now);

}

void animation(GLFWwindow* window, ModelStore& model_store, const Model_Refs& model_refs,
	Animation_Flags& animation_on, Animation_State& state, double now, double frame_delta,
	glm::vec3& requested_move) {
	if (animation_on.at("mouse_rotate")) {
		rotate_whit_mouse(window, model_store, model_refs.at("head").value(),
			model_refs.at("body").value(), state.previous_mouse_pos);
	}
	else {
		state.previous_mouse_pos.reset();
	}
	if (animation_on.at("move")) {
		state.walk_elapsed += frame_delta;
		const glm::vec3 forward_delta = animation_walk(model_store, model_refs, static_cast<float>(state.walk_elapsed),
			static_cast<float>(frame_delta));
		const auto pressed = [&](int key) { return glfwGetKey(window, key) == GLFW_PRESS ? 1.0f : 0.0f; };
		glm::vec2 input(pressed(GLFW_KEY_D) - pressed(GLFW_KEY_A),
			pressed(GLFW_KEY_W) - pressed(GLFW_KEY_S));
		const float input_length = glm::length(input);
		if (input_length > 0.0f) {
			input /= input_length; // 대각선도 같은 속도로 이동한다.
			// 머리의 수평 방향: A=Y+90, S=Y+180, D=Y+270.
			const glm::vec3 right_delta(-forward_delta.z, 0.0f, forward_delta.x);
			requested_move += forward_delta * input.y + right_delta * input.x;
			// resolve_frame_motion()의 충돌 검사 후 move(body_ref, applied_move)로 적용한다.
		}
	}
	else {
		state.walk_elapsed = 0.0;
		for (const Model_Ref leg_ref : { model_refs.at("left_leg").value(), model_refs.at("right_leg").value() }) {
			const glm::vec3 rotation = model_store.get_transe_info(leg_ref).rotation;
			if (rotation != glm::vec3(0.0f)) {
				model_store.rotate(leg_ref, -rotation);
			}
		}
	}
	if (animation_on.at("size")) {
		aniamrion_size(model_store, model_refs.at("body").value(), state.start_time);
	}
}
