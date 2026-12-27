#pragma once

#include <Renderer/Camera.h>

#include <Math/Math.h>

namespace Mofai::Editor
{
    struct CameraRay
    {
        Math::Vector3 Origin{0.0f};
        Math::Vector3 Direction{0.0f, 0.0f, -1.0f};
    };

    class EditorCamera
    {
    public:
        EditorCamera();

        [[nodiscard]] const Math::Matrix4& GetViewMatrix() const noexcept;
        [[nodiscard]] const Math::Matrix4& GetProjectionMatrix() const noexcept;
        [[nodiscard]] ProjectionType GetProjectionType() const noexcept;
        [[nodiscard]] float GetAspectRatio() const noexcept;
        [[nodiscard]] float GetVerticalFovDegrees() const noexcept;
        [[nodiscard]] float GetOrthographicHeight() const noexcept;
        [[nodiscard]] float GetNearPlane() const noexcept;
        [[nodiscard]] float GetFarPlane() const noexcept;

        [[nodiscard]] const Math::Vector3& GetPosition() const noexcept { return m_Position; }
        [[nodiscard]] const Math::Vector3& GetPivot() const noexcept { return m_Pivot; }
        [[nodiscard]] float GetDistance() const noexcept { return m_Distance; }
        [[nodiscard]] float GetYawRadians() const noexcept { return m_YawRadians; }
        [[nodiscard]] float GetPitchRadians() const noexcept { return m_PitchRadians; }
        [[nodiscard]] Math::Quaternion GetOrientation() const noexcept;
        [[nodiscard]] Math::Vector3 GetForward() const noexcept;
        [[nodiscard]] Math::Vector3 GetRight() const noexcept;
        [[nodiscard]] Math::Vector3 GetUp() const noexcept;
        [[nodiscard]] Transform GetTransform() const noexcept;
        [[nodiscard]] float GetViewportWidth() const noexcept { return m_ViewportWidth; }
        [[nodiscard]] float GetViewportHeight() const noexcept { return m_ViewportHeight; }
        [[nodiscard]] float GetFlySpeed() const noexcept { return m_FlySpeed; }

        void SetFlySpeed(float speed) noexcept;
        void SetVerticalFovDegrees(float degrees) noexcept;
        void SetViewportSize(float width, float height) noexcept;
        void Reset() noexcept;
        void SetProjectionMode(ProjectionType projectionType) noexcept;
        void ToggleProjectionMode() noexcept;

        void Orbit(float yawDeltaRadians, float pitchDeltaRadians) noexcept;
        void Pan(float deltaX, float deltaY, float viewportWidth, float viewportHeight) noexcept;
        void Zoom(float wheelDelta) noexcept;
        void FlyLook(float yawDeltaRadians, float pitchDeltaRadians) noexcept;
        void FlyMove(
            float forwardInput,
            float rightInput,
            float upInput,
            float deltaSeconds,
            bool boost = false) noexcept;
        void Focus(const Math::Vector3& center, float radius) noexcept;

        [[nodiscard]] CameraRay ScreenPointToRay(float x, float y) const noexcept;
        [[nodiscard]] bool WorldToScreen(const Math::Vector3& world, Math::Vector2& screen) const noexcept;

    private:
        void UpdateViewMatrix() noexcept;
        void UpdatePositionFromPivot() noexcept;
        void UpdatePivotFromPosition() noexcept;
        void ApplyProjection() noexcept;
        void ApplyOrientationDelta(float yawDeltaRadians, float pitchDeltaRadians) noexcept;

        Camera m_Camera;
        Math::Matrix4 m_ViewMatrix{1.0f};
        Math::Vector3 m_Position{0.0f, 0.0f, 3.5f};
        Math::Vector3 m_Pivot{0.0f};
        float m_Distance = 3.5f;
        float m_YawRadians = 0.0f;
        float m_PitchRadians = 0.0f;
        float m_VerticalFovDegrees = 45.0f;
        float m_OrthographicHeight = 10.0f;
        float m_AspectRatio = 16.0f / 9.0f;
        float m_NearPlane = 0.1f;
        float m_FarPlane = 1000.0f;
        float m_ViewportWidth = 1600.0f;
        float m_ViewportHeight = 900.0f;
        float m_FlySpeed = 5.0f;
    };
}
