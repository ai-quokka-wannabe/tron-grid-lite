/*
    Copyright (C) 2026 The AiQuokkaWannabe Authors https://github.com/ai-quokka-wannabe/tron-grid-lite

    This program is free software: you can redistribute it and/or modify it under the terms of
    the GNU General Public License as published by the Free Software Foundation, either version
    3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
    See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along with this program.
    If not, see https://www.gnu.org/licenses/.
*/

#include "world_stage.hpp"
#include "orbs.hpp"
#include "stage.hpp"
#include "world_definition.hpp"
#include <math/matrix.hpp>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{

    /*!
        The placeholder body: a neon dart the size the roster says a body is.

        Six vertices, eight faces. The nose reaches -Z because `forwardFor` faces -Z at rest, and
        the waist sits well behind the middle so the long slender end is unmistakably the front —
        a spectator's first question about a creature is which way it is going. Height comes from
        the roster's own constant so the placeholder stands exactly as tall as the body physics
        moves; length likewise. Width has no constant yet, so the dart is simply narrower than it
        is long, which is what makes the heading readable from above.
    */
    [[nodiscard]] std::vector<BvhLib::Triangle> makePlaceholderBody(const std::uint32_t material)
    {
        constexpr float LENGTH{RosterLib::BODY_HALF_LENGTH};
        constexpr float HEIGHT{RosterLib::BODY_HALF_HEIGHT};
        constexpr float WIDTH{0.08f};
        constexpr float WAIST_Z{LENGTH * 0.5f};

        const MathLib::Vec3 nose{0.0f, 0.0f, -LENGTH};
        const MathLib::Vec3 tail{0.0f, 0.0f, LENGTH};
        const MathLib::Vec3 right{WIDTH, 0.0f, WAIST_Z};
        const MathLib::Vec3 left{-WIDTH, 0.0f, WAIST_Z};
        const MathLib::Vec3 top{0.0f, HEIGHT, WAIST_Z};
        const MathLib::Vec3 bottom{0.0f, -HEIGHT, WAIST_Z};

        const std::array<std::array<MathLib::Vec3, 3>, 8> faces{{{nose, right, top}, {nose, top, left}, {nose, left, bottom}, {nose, bottom, right}, {tail, top, right},
            {tail, left, top}, {tail, bottom, left}, {tail, right, bottom}}};

        std::vector<BvhLib::Triangle> triangles;
        triangles.reserve(faces.size());
        for (const std::array<MathLib::Vec3, 3>& face : faces) {
            triangles.push_back(BvhLib::Triangle{
                .v0 = face[0], .material = material, .edge1 = face[1] - face[0], .padding0 = 0u, .edge2 = face[2] - face[0], .padding1 = 0u});
        }
        return triangles;
    }

}

namespace WorldStageLib
{

    std::vector<WorldClientLib::InterpolatedCreature> benchmarkCreatures()
    {
        // Two rows of five on cell centres, clear of the glass and the pillars. Only the
        // camera moves, so every device sees the same placements throughout the flight.
        constexpr std::uint32_t COLUMNS{5u};
        constexpr std::uint32_t ROWS{2u};
        constexpr float FIRST_X{-9.0f};
        constexpr float FIRST_Z{-5.0f};
        constexpr float COLUMN_SPACING{4.0f};
        constexpr float ROW_SPACING{10.0f};
        std::vector<WorldClientLib::InterpolatedCreature> creatures;
        for (std::uint32_t index{0u}; index < (COLUMNS * ROWS); ++index) {
            const float x{FIRST_X + (static_cast<float>(index % COLUMNS) * COLUMN_SPACING)};
            const float z{FIRST_Z + (static_cast<float>(index / COLUMNS) * ROW_SPACING)};
            const float y{gridMeshHeight(x, z, GRID_FLOOR_CONFIG) + RosterLib::BODY_HALF_HEIGHT};
            creatures.push_back(WorldClientLib::InterpolatedCreature{.creature_id = index + 1u, .position = {x, y, z}});
        }
        return creatures;
    }

    WorldStage::WorldStage(BvhLib::Bvh grid, std::vector<Material> grid_materials, const std::uint32_t creature_capacity) :
        m_creature_capacity(creature_capacity),
        m_materials(std::move(grid_materials))
    {
        const std::uint32_t body_material{static_cast<std::uint32_t>(m_materials.size())};

        // Between the primary neon and the pillars in brightness: a being of light, not a lamp.
        m_materials.push_back(makeEmissive(MathLib::Vec3{0.60f, 0.85f, 0.95f}, MathLib::Vec3{2.00f, 3.40f, 4.00f}));

        m_scene.geometries.push_back(std::move(grid));
        m_scene.geometries.push_back(BvhLib::build(makePlaceholderBody(body_material)));
        m_scene.instances.push_back(BvhLib::makeInstance(m_scene.geometries.front(), 0u, MathLib::Mat4::identity()));

        // The orbs' shapes, one per glow level, built once: food is placed, never rebuilt.
        m_first_orb_geometry = OrbLib::appendShapes(m_scene.geometries, m_materials);
        m_grid_material_count = m_materials.size();
        m_own_geometry_count = m_scene.geometries.size();

        cacheOffsets();
    }

    void WorldStage::cacheOffsets()
    {
        std::uint32_t node_offset{0u};
        std::uint32_t triangle_offset{0u};
        m_node_offsets.clear();
        m_triangle_offsets.clear();
        m_node_offsets.reserve(m_scene.geometries.size());
        m_triangle_offsets.reserve(m_scene.geometries.size());
        for (const BvhLib::Bvh& geometry : m_scene.geometries) {
            m_node_offsets.push_back(node_offset);
            m_triangle_offsets.push_back(triangle_offset);
            node_offset += static_cast<std::uint32_t>(geometry.nodes.size());
            triangle_offset += static_cast<std::uint32_t>(geometry.triangles.size());
        }
    }

    void WorldStage::setBodies(const std::unordered_map<std::uint32_t, WorldClientLib::Body>& bodies)
    {
        // Back to the Grid, the placeholder and the orbs, then every shaped body in creature
        // order - a fixed order, so two spectators told the same bodies build the same buffers.
        m_scene.geometries.resize(m_own_geometry_count);
        m_materials.resize(m_grid_material_count);
        m_geometry_of.clear();

        std::vector<std::uint32_t> ids;
        ids.reserve(bodies.size());
        for (const auto& [creature_id, body] : bodies) {
            if (!body.empty()) {
                ids.push_back(creature_id);
            }
        }
        std::sort(ids.begin(), ids.end());

        for (const std::uint32_t creature_id : ids) {
            const WorldClientLib::Body& body{bodies.at(creature_id)};

            // The body's materials in the Grid's own rows, its triangles' slots rewritten to the
            // global table - exactly as `Stage` does for a hosted body; the model keeps its
            // local numbering, the world sees only global slots.
            const std::uint32_t material_base{static_cast<std::uint32_t>(m_materials.size())};
            for (const LnkRezMaterial& offered : body.materials) {
                Material material{};
                material.colour = MathLib::Vec3{offered.colour[0], offered.colour[1], offered.colour[2]};
                material.index_of_refraction = offered.index_of_refraction;
                material.emission = MathLib::Vec3{offered.emission[0], offered.emission[1], offered.emission[2]};
                material.transmission = offered.transmission;
                m_materials.push_back(material);
            }

            std::vector<BvhLib::Triangle> triangles;
            triangles.reserve(body.triangles.size());
            for (const LnkRezTriangle& triangle : body.triangles) {
                const LnkRezVertex& a{body.vertices[triangle.vertices[0]]};
                const LnkRezVertex& b{body.vertices[triangle.vertices[1]]};
                const LnkRezVertex& c{body.vertices[triangle.vertices[2]]};
                const MathLib::Vec3 v0{a.position[0], a.position[1], a.position[2]};
                const MathLib::Vec3 v1{b.position[0], b.position[1], b.position[2]};
                const MathLib::Vec3 v2{c.position[0], c.position[1], c.position[2]};
                triangles.push_back(BvhLib::Triangle{
                    .v0 = v0, .material = material_base + triangle.material, .edge1 = v1 - v0, .padding0 = 0u, .edge2 = v2 - v0, .padding1 = 0u});
            }

            m_geometry_of[creature_id] = static_cast<std::uint32_t>(m_scene.geometries.size());
            m_scene.geometries.push_back(BvhLib::build(std::move(triangles)));
        }

        cacheOffsets();
    }

    BvhLib::FlatScene WorldStage::flatScene() const
    {
        return BvhLib::flatten(m_scene);
    }

    std::vector<BvhLib::InstanceRecord> WorldStage::records(const std::vector<WorldClientLib::InterpolatedCreature>& creatures,
        const std::vector<LnkFoodState>& foods) const
    {
        if (creatures.size() > m_creature_capacity) {
            throw std::runtime_error{
                "More creatures than this stage was built for: " + std::to_string(creatures.size()) + " of " + std::to_string(m_creature_capacity) + "."};
        }
        if (foods.size() > LNK_TICK_STATE_MAX_FOOD) {
            throw std::runtime_error{"More orbs than a telling may hold: " + std::to_string(foods.size()) + " of " + std::to_string(LNK_TICK_STATE_MAX_FOOD) + "."};
        }

        std::vector<BvhLib::InstanceRecord> result;
        result.reserve(1u + creatures.size() + foods.size());
        result.push_back(BvhLib::flattenInstance(m_scene.instances.front(), m_node_offsets[0], m_triangle_offsets[0],
            static_cast<std::uint32_t>(m_scene.geometries[0].nodes.size())));

        for (const WorldClientLib::InterpolatedCreature& creature : creatures) {
            // Its own shape when REZ gave it one; the placeholder otherwise.
            const std::unordered_map<std::uint32_t, std::uint32_t>::const_iterator shaped{m_geometry_of.find(creature.creature_id)};
            const std::uint32_t geometry{(shaped != m_geometry_of.end()) ? shaped->second : 1u};
            const auto place = [&](const RosterLib::Pose& pose) {
                const BvhLib::Instance instance{BvhLib::makeInstance(m_scene.geometries[geometry], geometry, poseTransform(pose))};
                result.push_back(BvhLib::flattenInstance(instance, m_node_offsets[geometry], m_triangle_offsets[geometry],
                    static_cast<std::uint32_t>(m_scene.geometries[geometry].nodes.size())));
            };
            // The head, then every trailing segment, each at its own pose, all one geometry.
            place(RosterLib::Pose{
                .position = MathLib::Vec3{creature.position[0], creature.position[1], creature.position[2]}, .yaw = creature.yaw, .pitch = creature.pitch});
            const std::uint32_t segments{std::min(creature.segment_count, LNK_SEGMENTS_MAX)};
            for (std::uint32_t segment{0u}; segment + 1u < segments; ++segment) {
                const LnkSegmentPose& placed{creature.segments[segment]};
                place(RosterLib::Pose{.position = MathLib::Vec3{placed.position[0], placed.position[1], placed.position[2]}, .yaw = placed.yaw, .pitch = placed.pitch});
            }
        }

        // The orbs, after every body: each in the shape of its glow level, at its centre and size.
        for (const LnkFoodState& food : foods) {
            const std::uint32_t geometry{m_first_orb_geometry + OrbLib::glowLevel(food.quantity) - 1u};
            const BvhLib::Instance instance{BvhLib::makeInstance(m_scene.geometries[geometry], geometry, OrbLib::transform(food))};
            result.push_back(BvhLib::flattenInstance(instance, m_node_offsets[geometry], m_triangle_offsets[geometry],
                static_cast<std::uint32_t>(m_scene.geometries[geometry].nodes.size())));
        }
        if (result.size() > instanceCapacity()) {
            throw std::runtime_error{
                "More placements than this stage was built for: " + std::to_string(result.size()) + " of " + std::to_string(instanceCapacity()) + "."};
        }
        return result;
    }

}
