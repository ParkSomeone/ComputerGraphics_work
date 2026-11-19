
#include <GL/glew.h>
#include <GL/glfw3.h>

#include<gl/glm/glm/glm.hpp>
#include<gl/glm/glm/gtc/matrix_transform.hpp>
#include <gl/glm/glm/gtc/type_ptr.hpp>



#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#define MAX_LINE_LENGTH 512
using Model_Member_Id = std::uint64_t;
using Model_Group_Id = std::uint32_t;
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

struct Model {
    std::uint64_t model_id;			//모델의 id값
    std::optional<std::uint64_t>parent_id = std::nullopt;             //월드좌표계에서 같이 이동할 부모모델
    std::vector<std::uint64_t> child_ids;

    Model_Type model_type;
    const void* ebo_offset;             //맨 뒤에는 그룹의 마지막 인덱스를 저장해 크기를 구할때(그룹+1-그룹)으로 구하수 있게 함
    size_t ebo_size;					//각 그룹당 정점 개수
    bool is_on;                       //면의 켜짐 꺼짐
    Draw_Type draw_type;                //그리기타입

    glm::vec3 world_pivot;              //월드 단계 변환에 쓰는 모델 로컬 좌표의 pivot
    glm::vec3 pivot_offset;             //world_pivot이 위치해야할곳
    Model_transform transform;          //월드좌표계에서의 모델 변환
    glm::mat4 local_M{ 1.0f };        //로컬좌표계에서의 변환행렬
    glm::mat4 world_M{ 1.0f };        //월드좌표계에서의변환행렬
    //parent는 const형식이 알맞을것 같은데 const로 사용할 방법 강구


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

struct ModelGroup {
    ModelCategory category;
    std::uint64_t root_model_id;
    std::unordered_map<std::uint64_t, std::uint64_t> parts;		//1.그룹 내의 번호, 그룹내 모델의 실제 id
};

using ModelGroupId = std::uint64_t;
using GroupModelId = std::uint32_t;

struct ModelRef {
    ModelGroupId group_id;
    GroupModelId model_id;
};

struct Model {
    GroupModelId model_id = 0;
    Model_Type model_type{};
    Draw_Type draw_type{};

    std::optional<GroupModelId> parent_id;
    std::vector<GroupModelId> child_ids;

    glm::vec3 world_pivot{ 0.0f };
    glm::vec3 pivot_offset{ 0.0f };
    Model_transform transform{};

    glm::mat4 local_M{ 1.0f };
    glm::mat4 world_M{ 1.0f };
    size_t ebo_size = 0;
    const void* ebo_offset = nullptr;
    bool is_on = true;
};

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
    std::unordered_map<GroupModelId, Model> members;
    std::vector<GroupModelId> creation_order;
    GroupModelId next_member_id = 1; // 0은 루트 모델
};

class ModelStore {
public:
    std::optional<ModelRef> create_model(const Base_models& bases, const ModelCreateInfo& info, std::optional<ModelRef> parent = std::nullopt) {
        Model model{};

        if (!load_model(bases, info.model_type, info.draw_type, model)) {
            return std::nullopt;
        }

        ModelGroupId group_id;
        GroupModelId member_id;

        if (parent.has_value()) {
            // 자식은 부모와 같은 그룹에 들어감
            auto group_it = groups_.find(parent->group_id);
            if (group_it == groups_.end()) return std::nullopt;

            auto parent_it =
                group_it->second.members.find(parent->model_id);
            if (parent_it == group_it->second.members.end()) {
                return std::nullopt;
            }

            group_id = parent->group_id;
            member_id = group_it->second.next_member_id++;
            model.parent_id = parent->model_id;
        }
        else {
            // 최상위 모델은 새 그룹의 0번 멤버
            group_id = next_group_id_++;
            member_id = 0;
            model.parent_id = std::nullopt;

            ModelGroup new_group{};
            new_group.category = info.root_category;
            groups_.emplace(group_id, std::move(new_group));
        }

        model.model_id = member_id;

        ModelGroup& group = groups_.at(group_id);
        auto [model_it, inserted] =
            group.members.emplace(member_id, std::move(model));

        if (!inserted) return std::nullopt;

        group.creation_order.push_back(member_id);

        // 요청한 초기화 순서
        init_local_model(
            model_it->second,
            info.local_axis,
            info.world_axis,
            info.size);

        init_world_model(
            model_it->second,
            model_it->second.parent_id,
            info.parent_anchor_pos);

        if (parent.has_value()) {
            group.members.at(parent->model_id)
                .child_ids.push_back(member_id);
        }

        set_world_M(ModelRef{ group_id, member_id });
        return ModelRef{ group_id, member_id };
    }

    Model* find_model(ModelRef ref);

    void move(ModelRef ref, /* 이동 인자 */);
    void rotate(ModelRef ref, const glm::vec3& delta);
    void resize(ModelRef ref, const glm::vec3& delta);

    void update_dirty_world_matrices();

private:
    std::unordered_map<ModelGroupId, ModelGroup> groups_;
    ModelGroupId next_group_id_ = 1;

    void init_world_model(
        Model& model,
        std::optional<GroupModelId> parent_id,
        const glm::vec3& parent_anchor_pos);

    void set_world_M(ModelRef ref);
};