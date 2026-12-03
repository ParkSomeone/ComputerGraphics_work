/*
    // 부모 부착점이 로컬 원점인 카메라 자세를 만든다.
    glm::mat4 camera_rotation(1.0f);
    camera_rotation = glm::rotate(
        camera_rotation,
        glm::radians(camera.transform.rotation.x),
        glm::vec3(1.0f, 0.0f, 0.0f));
    camera_rotation = glm::rotate(
        camera_rotation,
        glm::radians(camera.transform.rotation.y),
        glm::vec3(0.0f, 1.0f, 0.0f));
    camera_rotation = glm::rotate(
        camera_rotation,
        glm::radians(camera.transform.rotation.z),
        glm::vec3(0.0f, 0.0f, 1.0f));

    const glm::vec3 direction = glm::normalize(glm::vec3(
        camera_rotation * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));

    Camera_pose local{};
    local.up = glm::normalize(glm::vec3(
        camera_rotation * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));

    const glm::vec3 offset = camera.transform.translate;

    switch (camera.attach_type) {
    case Camera_Attachment_Type::Eye:
        local.eye = offset;
        local.at = offset + direction * camera.look_distance;
        break;

    case Camera_Attachment_Type::At:
        local.at = offset;
        local.eye = offset - direction * camera.look_distance;
        break;

    default:
        std::cerr << "CameraStore::make_V_pose: invalid attachment type"
                  << std::endl;
        return std::nullopt;
    }

    Camera_pose world = local;

    if (camera.parent_attachment_info.has_value()) {
        const Camera_Parent_Attachment& attachment =
            *camera.parent_attachment_info;

        model_store.update_dirty_world_matrices(
            attachment.parent_model_ref);

        Model* parent =
            model_store.find_model(attachment.parent_model_ref);

        if (parent == nullptr) {
            return std::nullopt;
        }

        // eye와 at은 부모 모델의 정점과 같은 부모 로컬 좌표의 점이다.
        // offset은 attach_type 쪽 점에 적용되므로 pivot에 더해 변환한다.
        world.eye = glm::vec3(
            parent->world_M *
            glm::vec4(attachment.pivot + local.eye, 1.0f));

        world.at = glm::vec3(
            parent->world_M *
            glm::vec4(attachment.pivot + local.at, 1.0f));

        // up은 점이 아니라 방향이므로 이동 성분 없이 변환한다.
        world.up = glm::normalize(
            glm::mat3(parent->world_M) * local.up);
    }

    return glm::lookAt(world.eye, world.at, world.up);
*/