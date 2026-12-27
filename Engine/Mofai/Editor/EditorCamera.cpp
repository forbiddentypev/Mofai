#include "EditorCamera.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace Mofai::Editor
{
    namespace
    {
        constexpr float MaxPitchRadians = 1.553343034f; // 89 degrees
        constexpr float MinDistance = 0.05f;
        constexpr float MaxDistance = 10000.0f;
        constexpr float MinOrthographicHeight = 0.05f;
        constexpr float MaxOrthographicHeight = 5000.0f;
        constexpr float ZoomSensitivity = 0.15f;
        constexpr float FlyBoostMultiplier = 3.0f;
        constexpr float FocusMargin = 1.15f;
        constexpr float OrthographicFocusMargin = 2.3f;

        bool IsFinite3(const Math::Vector3& value) noexcept
        {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        }

        bool IsValidViewportSize(float width, float height) noexcept
        {
            return std::isfinite(width) && std::isfinite(height) && width > 0.0f && height > 0.0f;
        }
    }

    EditorCamera::EditorCamera()
    {
        m_Camera.SetPerspective(
            m_VerticalFovDegrees, m_AspectRatio, m_NearPlane, m_FarPlane);
        UpdateViewMatrix();
    }

    Math::Quaternion EditorCamera::GetOrientation() const noexcept
    {
        const Math::Quaternion yaw = glm::angleAxis(m_YawRadians, Math::Vector3{0.0f, 1.0f, 0.0f});
        const Math::Quaternion pitch = glm::angleAxis(m_PitchRadians, Math::Vector3{1.0f, 0.0f, 0.0f});
        return glm::normalize(yaw * pitch);
    }

    Math::Vector3 EditorCamera::GetForward() const noexcept
    {
        return GetOrientation() * Math::Vector3{0.0f, 0.0f, -1.0f};
    }

    Math::Vector3 EditorCamera::GetRight() const noexcept
    {
        return GetOrientation() * Math::Vector3{1.0f, 0.0f, 0.0f};
    }

    Math::Vector3 EditorCamera::GetUp() const noexcept
    {
        return GetOrientation() * Math::Vector3{0.0f, 1.0f, 0.0f};
    }

    Transform EditorCamera::GetTransform() const noexcept
    {
        Transform transform;
        transform.Position = m_Position;
        transform.Rotation = GetOrientation();
        return transform;
    }

    const Math::Matrix4& EditorCamera::GetViewMatrix() const noexcept
    {
        return m_ViewMatrix;
    }

    const Math::Matrix4& EditorCamera::GetProjectionMatrix() const noexcept
    {
        return m_Camera.GetProjectionMatrix();
    }

    ProjectionType EditorCamera::GetProjectionType() const noexcept
    {
        return m_Camera.GetProjectionType();
    }

    float EditorCamera::GetAspectRatio() const noexcept { return m_AspectRatio; }
    float EditorCamera::GetVerticalFovDegrees() const noexcept { return m_VerticalFovDegrees; }
    float EditorCamera::GetOrthographicHeight() const noexcept { return m_OrthographicHeight; }
    float EditorCamera::GetNearPlane() const noexcept { return m_NearPlane; }
    float EditorCamera::GetFarPlane() const noexcept { return m_FarPlane; }

    void EditorCamera::SetFlySpeed(float speed) noexcept
    {
        if (std::isfinite(speed) && speed > 0.0f)
            m_FlySpeed = speed;
    }

    void EditorCamera::SetVerticalFovDegrees(float degrees) noexcept
    {
        if (!std::isfinite(degrees))
            return;
        m_VerticalFovDegrees = std::clamp(degrees, 15.0f, 120.0f);
        ApplyProjection();
    }

    void EditorCamera::SetViewportSize(float width, float height) noexcept
    {
        if (!IsValidViewportSize(width, height))
        {
            m_ViewportWidth = 0.0f;
            m_ViewportHeight = 0.0f;
            return;
        }
        const float aspect = width / height;
        if (!std::isfinite(aspect) || aspect <= 0.0f)
            return;
        m_ViewportWidth = width;
        m_ViewportHeight = height;
        m_AspectRatio = aspect;
        m_Camera.SetAspectRatio(m_AspectRatio);
    }

    void EditorCamera::Reset() noexcept
    {
        m_Pivot = Math::Vector3{0.0f};
        m_Distance = 3.5f;
        m_YawRadians = 0.0f;
        m_PitchRadians = 0.0f;
        m_VerticalFovDegrees = 45.0f;
        m_OrthographicHeight = 10.0f;
        m_NearPlane = 0.1f;
        m_FarPlane = 1000.0f;
        m_FlySpeed = 5.0f;
        if (!std::isfinite(m_AspectRatio) || m_AspectRatio <= 0.0f)
            m_AspectRatio = 16.0f / 9.0f;
        m_Camera.SetPerspective(m_VerticalFovDegrees, m_AspectRatio, m_NearPlane, m_FarPlane);
        UpdatePositionFromPivot();
    }

    void EditorCamera::SetProjectionMode(ProjectionType projectionType) noexcept
    {
        if (m_Camera.GetProjectionType() == projectionType)
            return;
        if (projectionType == ProjectionType::Orthographic)
        {
            const float halfFov = glm::radians(m_VerticalFovDegrees) * 0.5f;
            const float visibleHeight = 2.0f * m_Distance * std::tan(halfFov);
            if (std::isfinite(visibleHeight) && visibleHeight > 0.0f)
                m_OrthographicHeight = std::clamp(
                    visibleHeight, MinOrthographicHeight, MaxOrthographicHeight);
            m_Camera.SetOrthographic(
                m_OrthographicHeight, m_AspectRatio, m_NearPlane, m_FarPlane);
        }
        else
        {
            const float halfFov = glm::radians(m_VerticalFovDegrees) * 0.5f;
            const float tangent = std::tan(halfFov);
            if (std::isfinite(tangent) && tangent > 0.0f)
                m_Distance = std::clamp(
                    m_OrthographicHeight / (2.0f * tangent), MinDistance, MaxDistance);
            UpdatePositionFromPivot();
            m_Camera.SetPerspective(
                m_VerticalFovDegrees, m_AspectRatio, m_NearPlane, m_FarPlane);
        }
    }

    void EditorCamera::ToggleProjectionMode() noexcept
    {
        SetProjectionMode(m_Camera.GetProjectionType() == ProjectionType::Perspective
            ? ProjectionType::Orthographic
            : ProjectionType::Perspective);
    }

    void EditorCamera::ApplyProjection() noexcept
    {
        if (m_Camera.GetProjectionType() == ProjectionType::Orthographic)
            m_Camera.SetOrthographic(
                m_OrthographicHeight, m_AspectRatio, m_NearPlane, m_FarPlane);
        else
            m_Camera.SetPerspective(
                m_VerticalFovDegrees, m_AspectRatio, m_NearPlane, m_FarPlane);
    }

    void EditorCamera::UpdateViewMatrix() noexcept
    {
        m_ViewMatrix = m_Camera.GetViewMatrix(GetTransform());
    }

    void EditorCamera::UpdatePositionFromPivot() noexcept
    {
        m_Position = m_Pivot - GetForward() * m_Distance;
        UpdateViewMatrix();
    }

    void EditorCamera::UpdatePivotFromPosition() noexcept
    {
        m_Pivot = m_Position + GetForward() * m_Distance;
        UpdateViewMatrix();
    }

    void EditorCamera::ApplyOrientationDelta(float yawDeltaRadians, float pitchDeltaRadians) noexcept
    {
        m_YawRadians += yawDeltaRadians;
        m_PitchRadians = std::clamp(
            m_PitchRadians + pitchDeltaRadians, -MaxPitchRadians, MaxPitchRadians);
        if (!std::isfinite(m_YawRadians))
            m_YawRadians = 0.0f;
    }

    void EditorCamera::Orbit(float yawDeltaRadians, float pitchDeltaRadians) noexcept
    {
        if (!std::isfinite(yawDeltaRadians) || !std::isfinite(pitchDeltaRadians))
            return;
        ApplyOrientationDelta(yawDeltaRadians, pitchDeltaRadians);
        UpdatePositionFromPivot();
    }

    void EditorCamera::Pan(
        float deltaX,
        float deltaY,
        float viewportWidth,
        float viewportHeight) noexcept
    {
        if (!std::isfinite(deltaX) || !std::isfinite(deltaY) ||
            !IsValidViewportSize(viewportWidth, viewportHeight))
            return;

        float visibleHeight = m_OrthographicHeight;
        if (m_Camera.GetProjectionType() == ProjectionType::Perspective)
        {
            const float halfFov = glm::radians(m_VerticalFovDegrees) * 0.5f;
            visibleHeight = 2.0f * m_Distance * std::tan(halfFov);
        }
        if (!std::isfinite(visibleHeight) || visibleHeight <= 0.0f)
            return;

        const float worldPerPixel = visibleHeight / viewportHeight;
        const Math::Vector3 offset =
            (-GetRight() * deltaX + GetUp() * deltaY) * worldPerPixel;
        if (!IsFinite3(offset))
            return;
        m_Pivot += offset;
        UpdatePositionFromPivot();
    }

    void EditorCamera::Zoom(float wheelDelta) noexcept
    {
        if (!std::isfinite(wheelDelta) || wheelDelta == 0.0f)
            return;
        const float scale = std::exp(-wheelDelta * ZoomSensitivity);
        if (!std::isfinite(scale) || scale <= 0.0f)
            return;
        if (m_Camera.GetProjectionType() == ProjectionType::Orthographic)
        {
            m_OrthographicHeight = std::clamp(
                m_OrthographicHeight * scale, MinOrthographicHeight, MaxOrthographicHeight);
            ApplyProjection();
            return;
        }
        m_Distance = std::clamp(m_Distance * scale, MinDistance, MaxDistance);
        UpdatePositionFromPivot();
    }

    void EditorCamera::FlyLook(float yawDeltaRadians, float pitchDeltaRadians) noexcept
    {
        if (!std::isfinite(yawDeltaRadians) || !std::isfinite(pitchDeltaRadians))
            return;
        ApplyOrientationDelta(yawDeltaRadians, pitchDeltaRadians);
        UpdatePivotFromPosition();
    }

    void EditorCamera::FlyMove(
        float forwardInput,
        float rightInput,
        float upInput,
        float deltaSeconds,
        bool boost) noexcept
    {
        if (!std::isfinite(forwardInput) || !std::isfinite(rightInput) ||
            !std::isfinite(upInput) || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f)
            return;

        Math::Vector3 direction =
            GetForward() * forwardInput + GetRight() * rightInput + GetUp() * upInput;
        const float length = glm::length(direction);
        if (!std::isfinite(length) || length <= 1e-6f)
            return;
        direction /= length;
        const float speed = m_FlySpeed * (boost ? FlyBoostMultiplier : 1.0f);
        m_Position += direction * (speed * deltaSeconds);
        UpdatePivotFromPosition();
    }

    void EditorCamera::Focus(const Math::Vector3& center, float radius) noexcept
    {
        if (!IsFinite3(center) || !std::isfinite(radius))
            return;
        const float safeRadius = std::max(radius, 0.05f);
        m_Pivot = center;
        if (m_Camera.GetProjectionType() == ProjectionType::Orthographic)
        {
            m_OrthographicHeight = std::clamp(
                safeRadius * OrthographicFocusMargin, MinOrthographicHeight, MaxOrthographicHeight);
            ApplyProjection();
        }
        const float halfFov = glm::radians(m_VerticalFovDegrees) * 0.5f;
        const float sine = std::sin(halfFov);
        if (std::isfinite(sine) && sine > 1e-4f)
        {
            m_Distance = std::clamp(
                safeRadius * FocusMargin / sine, MinDistance, MaxDistance);
        }
        UpdatePositionFromPivot();
    }

    CameraRay EditorCamera::ScreenPointToRay(float x, float y) const noexcept
    {
        CameraRay ray;
        ray.Origin = m_Position;
        ray.Direction = GetForward();
        if (!IsValidViewportSize(m_ViewportWidth, m_ViewportHeight) ||
            !std::isfinite(x) || !std::isfinite(y))
            return ray;

        const float ndcX = (x / m_ViewportWidth) * 2.0f - 1.0f;
        const float ndcY = 1.0f - (y / m_ViewportHeight) * 2.0f;
        const Math::Matrix4 inverseViewProjection =
            glm::inverse(m_Camera.GetProjectionMatrix() * m_ViewMatrix);
        const Math::Vector4 nearClip = inverseViewProjection * Math::Vector4{ndcX, ndcY, -1.0f, 1.0f};
        const Math::Vector4 farClip = inverseViewProjection * Math::Vector4{ndcX, ndcY, 1.0f, 1.0f};
        if (std::fabs(nearClip.w) <= 1e-6f || std::fabs(farClip.w) <= 1e-6f)
            return ray;
        const Math::Vector3 nearPoint = Math::Vector3{nearClip.x, nearClip.y, nearClip.z} / nearClip.w;
        const Math::Vector3 farPoint = Math::Vector3{farClip.x, farClip.y, farClip.z} / farClip.w;
        const Math::Vector3 farDirection = farPoint - nearPoint;
        const float length = glm::length(farDirection);
        if (!IsFinite3(nearPoint) || !IsFinite3(farPoint) ||
            !std::isfinite(length) || length <= 1e-6f)
            return ray;

        ray.Origin = m_Camera.GetProjectionType() == ProjectionType::Perspective
            ? m_Position
            : nearPoint;
        ray.Direction = farDirection / length;
        return ray;
    }

    bool EditorCamera::WorldToScreen(const Math::Vector3& world, Math::Vector2& screen) const noexcept
    {
        if (!IsValidViewportSize(m_ViewportWidth, m_ViewportHeight) || !IsFinite3(world))
            return false;
        const Math::Vector4 clip =
            m_Camera.GetProjectionMatrix() * m_ViewMatrix * Math::Vector4{world.x, world.y, world.z, 1.0f};
        if (std::fabs(clip.w) <= 1e-6f)
            return false;
        if (m_Camera.GetProjectionType() == ProjectionType::Perspective && clip.w <= 0.0f)
            return false;
        const Math::Vector3 ndc{clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
        if (!IsFinite3(ndc))
            return false;
        screen.x = (ndc.x * 0.5f + 0.5f) * m_ViewportWidth;
        screen.y = (0.5f - ndc.y * 0.5f) * m_ViewportHeight;
        return std::isfinite(screen.x) && std::isfinite(screen.y);
    }
}
