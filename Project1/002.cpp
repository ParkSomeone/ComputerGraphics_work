
#include <GL/glew.h>
#include <GL/glfw3.h>

#include<gl/glm/glm/glm.hpp>
#include<gl/glm/glm/gtc/matrix_transform.hpp>
#include <gl/glm/glm/gtc/type_ptr.hpp>
#include<iostream>



#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>
#include<utility>//std::move 사용 목적

#define MAX_LINE_LENGTH 512
using Model_Member_Id = std::uint64_t;
using Model_Group_Id = std::uint32_t;
enum class Draw_Type { Points, Triangles, Lines };
enum class Model_Type { Axis, Cube };
enum class Camera_Projection_Type { Ortho, Perspective };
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

//new
struct ModelGroup {
	ModelCategory category;             //모델의 카테고리지정(아직 적용 생각 x)
	std::uint64_t root_model_id;        //그룹의 root모델의 id값
	std::unordered_map<std::uint64_t, std::uint64_t> parts;		//1.그룹 내의 번호, 그룹내 모델의 실제 id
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
	size_t ebo_size = 0;
	const void* ebo_offset = nullptr;
	bool is_on = true;
};

//모델 생성시 초기화 할대 사용하는 값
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

class ModelStore {
private:
	std::unordered_map<Model_GroupId, ModelGroup> groups_;
	Model_GroupId next_group_id_ = 1;

	void init_world_model(Model& model, std::optional<Model_Member> parent_id, const glm::vec3& parent_anchor_pos) {

	}

	void set_world_M(Model_Ref ref);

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

	void move(Model_Ref ref, glm::bvec3 rotate_axis, glm::vec3 rotate_offset, float speed) {
		auto model = find_model(ref);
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
	}
	void rotate(Model_Ref ref, const glm::vec3& delta_rotate) {
		auto model = find_model(ref);
		model->transform.rotation += delta_rotate;
	}
	void resize(Model_Ref ref, const glm::vec3& delta_size) {
		auto model = find_model(ref);
		model->transform.scale += delta_size;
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

	void update_dirty_world_matrices() {
		

	}


};

