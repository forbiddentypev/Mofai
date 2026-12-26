#include "PhysicsDebug.h"

#include <cmath>

namespace Mofai
{
    namespace
    {
        constexpr float DebugPi = 3.14159265358979323846f;
        constexpr int CircleSegments = 24;
        constexpr int ArcSegments = 12;

        bool Finite(const Math::Vector3& value) noexcept
        {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        }

        Math::Vector3 TransformPoint(const Math::Matrix4& matrix, const Math::Vector3& point) noexcept
        {
            return Math::Vector3{matrix * Math::Vector4{point, 1.0f}};
        }

        void AddLine(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, const Math::Vector3& start, const Math::Vector3& end)
        {
            const Math::Vector3 a = TransformPoint(world, start);
            const Math::Vector3 b = TransformPoint(world, end);
            if (Finite(a) && Finite(b))
                lines.push_back({a, b});
        }

        void AddCircle(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, const Math::Vector3& center,
            const Math::Vector3& axisU, const Math::Vector3& axisV, float radius, int segments)
        {
            Math::Vector3 previous = center + axisU * radius;
            for (int i = 1; i <= segments; ++i)
            {
                const float angle = 2.0f * DebugPi * static_cast<float>(i) / static_cast<float>(segments);
                const Math::Vector3 next = center +
                    (axisU * std::cos(angle) + axisV * std::sin(angle)) * radius;
                AddLine(lines, world, previous, next);
                previous = next;
            }
        }

        void AddArc(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, const Math::Vector3& center,
            const Math::Vector3& axisU, const Math::Vector3& axisV, float radius,
            float startAngle, float endAngle, int segments)
        {
            auto pointAt = [&](float angle) {
                return center + (axisU * std::cos(angle) + axisV * std::sin(angle)) * radius;
            };
            Math::Vector3 previous = pointAt(startAngle);
            for (int i = 1; i <= segments; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(segments);
                const Math::Vector3 next = pointAt(startAngle + (endAngle - startAngle) * t);
                AddLine(lines, world, previous, next);
                previous = next;
            }
        }

        void BuildBoxLines(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, const Math::Vector3& halfExtents)
        {
            const float x = halfExtents.x, y = halfExtents.y, z = halfExtents.z;
            const Math::Vector3 corners[8] = {
                {-x, -y, -z}, { x, -y, -z}, { x,  y, -z}, {-x,  y, -z},
                {-x, -y,  z}, { x, -y,  z}, { x,  y,  z}, {-x,  y,  z}
            };
            constexpr int edges[12][2] = {
                {0, 1}, {1, 2}, {2, 3}, {3, 0},
                {4, 5}, {5, 6}, {6, 7}, {7, 4},
                {0, 4}, {1, 5}, {2, 6}, {3, 7}
            };
            for (const auto& edge : edges)
                AddLine(lines, world, corners[edge[0]], corners[edge[1]]);
        }

        void BuildSphereLines(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, float radius)
        {
            const Math::Vector3 center{0.0f};
            AddCircle(lines, world, center, {1, 0, 0}, {0, 1, 0}, radius, CircleSegments);
            AddCircle(lines, world, center, {1, 0, 0}, {0, 0, 1}, radius, CircleSegments);
            AddCircle(lines, world, center, {0, 1, 0}, {0, 0, 1}, radius, CircleSegments);
        }

        void BuildCapsuleLines(std::vector<PhysicsDebugLine>& lines,
            const Math::Matrix4& world, float radius, float height)
        {
            const float halfHeight = height * 0.5f;
            const Math::Vector3 top{0.0f, halfHeight, 0.0f};
            const Math::Vector3 bottom{0.0f, -halfHeight, 0.0f};
            AddCircle(lines, world, top, {1, 0, 0}, {0, 0, 1}, radius, CircleSegments);
            AddCircle(lines, world, bottom, {1, 0, 0}, {0, 0, 1}, radius, CircleSegments);
            for (const Math::Vector3& offset : {
                    Math::Vector3{1, 0, 0}, Math::Vector3{-1, 0, 0},
                    Math::Vector3{0, 0, 1}, Math::Vector3{0, 0, -1}})
            {
                AddLine(lines, world, bottom + offset * radius, top + offset * radius);
            }
            // Hemisphere arcs in the XY and YZ planes.
            AddArc(lines, world, top, {1, 0, 0}, {0, 1, 0}, radius, 0.0f, DebugPi, ArcSegments);
            AddArc(lines, world, top, {0, 0, 1}, {0, 1, 0}, radius, 0.0f, DebugPi, ArcSegments);
            AddArc(lines, world, bottom, {1, 0, 0}, {0, -1, 0}, radius, 0.0f, DebugPi, ArcSegments);
            AddArc(lines, world, bottom, {0, 0, 1}, {0, -1, 0}, radius, 0.0f, DebugPi, ArcSegments);
        }
    }

    std::vector<PhysicsDebugLine> BuildColliderDebugLines(
        const RigidBodyComponent& body, const Math::Matrix4& worldTransform)
    {
        std::vector<PhysicsDebugLine> lines;
        if (!PhysicsWorld::IsValidRigidBody(body))
            return lines;
        for (int column = 0; column < 4; ++column)
            for (int row = 0; row < 4; ++row)
                if (!std::isfinite(worldTransform[column][row]))
                    return lines;
        switch (body.Shape)
        {
            case ColliderShape::Box:
                BuildBoxLines(lines, worldTransform, body.HalfExtents);
                break;
            case ColliderShape::Sphere:
                BuildSphereLines(lines, worldTransform, body.Radius);
                break;
            case ColliderShape::Capsule:
                BuildCapsuleLines(lines, worldTransform, body.Radius, body.Height);
                break;
            case ColliderShape::Plane:
                // A 10x10 reference grid in the local XZ plane communicates orientation and position.
                for (int line = -5; line <= 5; ++line)
                {
                    const float value = static_cast<float>(line);
                    AddLine(lines, worldTransform, {-5.0f, 0.0f, value}, {5.0f, 0.0f, value});
                    AddLine(lines, worldTransform, {value, 0.0f, -5.0f}, {value, 0.0f, 5.0f});
                }
                break;
            default:
                break;
        }
        return lines;
    }

    std::vector<PhysicsDebugLine> BuildScenePhysicsDebugLines(const Scene& scene)
    {
        std::vector<PhysicsDebugLine> lines;
        scene.GetRegistry().Each<RigidBodyComponent, Transform>(
            [&](Entity entity, const RigidBodyComponent& body, const Transform&) {
                if (!scene.GetRegistry().IsAlive(entity))
                    return;
                std::vector<PhysicsDebugLine> bodyLines;
                try
                {
                    bodyLines = BuildColliderDebugLines(body, scene.GetWorldTransform(entity));
                }
                catch (const std::exception&)
                {
                    return;
                }
                lines.insert(lines.end(), bodyLines.begin(), bodyLines.end());
            });
        return lines;
    }
}
