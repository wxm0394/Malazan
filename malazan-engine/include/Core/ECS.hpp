#pragma once
#include <vector>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <cstdint>
#include <cassert>
#include <tuple>
#include <algorithm>
#include <limits>
#include <compare>
#include <functional>

namespace Malazan {

// 强类型带代际计数器的实体句柄：
// 1) 杜绝 Entity 与 int/size_t 隐式互转导致的传参错位（编译期直接拦截）
// 2) 通过 index + generation 防止销毁并复用槽位后的 ABA 悬空引用
struct Entity {
    static constexpr uint32_t INVALID_INDEX = 0xFFFFFFFFu;

    uint32_t index{INVALID_INDEX};
    uint32_t generation{0};

    [[nodiscard]] constexpr bool is_null() const noexcept { return index == INVALID_INDEX; }
    [[nodiscard]] constexpr bool valid() const noexcept { return !is_null(); }
    [[nodiscard]] constexpr uint64_t raw() const noexcept {
        return (static_cast<uint64_t>(generation) << 32) | static_cast<uint64_t>(index);
    }

    static constexpr Entity from_raw(uint64_t v) noexcept {
        return Entity{
            static_cast<uint32_t>(v & 0xFFFFFFFFull),
            static_cast<uint32_t>(v >> 32)
        };
    }

    // 兼容旧版整数实体 ID（v1/v2 旧存档反序列化）
    static constexpr Entity from_legacy_id(uint32_t id) noexcept {
        return (id == INVALID_INDEX) ? Entity{INVALID_INDEX, 0u} : Entity{id, 1u};
    }

    constexpr bool operator==(const Entity&) const noexcept = default;
    constexpr auto operator<=>(const Entity& o) const noexcept {
        if (index != o.index) return index <=> o.index;
        return generation <=> o.generation;
    }
};

constexpr Entity NULL_ENTITY{Entity::INVALID_INDEX, 0u};

// 稀疏集接口基类
class ISparsePool {
public:
    virtual ~ISparsePool() = default;
    virtual void remove(Entity entity) = 0;
    virtual bool has(Entity entity) const = 0;
    [[nodiscard]] virtual size_t size() const = 0;
    [[nodiscard]] virtual const std::vector<Entity>& entities() const = 0;
};

// 具体的组件稀疏集存储（Data-Oriented Design，内存密集连续，带代际校验）
template <typename T>
class SparsePool : public ISparsePool {
public:
    static constexpr uint32_t INVALID_DENSE = 0xFFFFFFFFu;

    template <typename... Args>
    T& emplace(Entity entity, Args&&... args) {
        assert(!entity.is_null() && "Cannot emplace component on NULL_ENTITY!");

        if (entity.index < m_sparse.size() && m_sparse[entity.index] != INVALID_DENSE) {
            size_t dense_idx = m_sparse[entity.index];
            if (m_dense_entities[dense_idx] == entity) {
                m_dense[dense_idx] = T{std::forward<Args>(args)...};
                return m_dense[dense_idx];
            }
            // 同槽位存在旧代际残留（极端情况）：先移除旧代际再写入新代际
            remove(m_dense_entities[dense_idx]);
        }

        if (entity.index >= m_sparse.size()) {
            m_sparse.resize(static_cast<size_t>(entity.index) + 1, INVALID_DENSE);
        }

        size_t dense_idx = m_dense.size();
        m_sparse[entity.index] = static_cast<uint32_t>(dense_idx);
        m_dense_entities.push_back(entity);
        m_dense.emplace_back(std::forward<Args>(args)...);

        return m_dense.back();
    }

    void remove(Entity entity) override {
        if (!has(entity)) return;

        size_t dense_idx = m_sparse[entity.index];
        size_t last_idx = m_dense.size() - 1;

        if (dense_idx != last_idx) {
            Entity last_entity = m_dense_entities[last_idx];
            m_dense[dense_idx] = std::move(m_dense[last_idx]);
            m_dense_entities[dense_idx] = last_entity;
            m_sparse[last_entity.index] = static_cast<uint32_t>(dense_idx);
        }

        m_dense.pop_back();
        m_dense_entities.pop_back();
        m_sparse[entity.index] = INVALID_DENSE;
    }

    [[nodiscard]] bool has(Entity entity) const override {
        if (entity.is_null() || entity.index >= m_sparse.size()) return false;
        uint32_t dense_idx = m_sparse[entity.index];
        return dense_idx != INVALID_DENSE && m_dense_entities[dense_idx] == entity;
    }

    [[nodiscard]] T& get(Entity entity) {
        assert(has(entity) && "Entity does not have component (or stale generation)!");
        return m_dense[m_sparse[entity.index]];
    }

    [[nodiscard]] const T& get(Entity entity) const {
        assert(has(entity) && "Entity does not have component (or stale generation)!");
        return m_dense[m_sparse[entity.index]];
    }

    [[nodiscard]] size_t size() const override {
        return m_dense.size();
    }

    [[nodiscard]] const std::vector<Entity>& entities() const override {
        return m_dense_entities;
    }

    [[nodiscard]] std::vector<T>& dense() {
        return m_dense;
    }

private:
    std::vector<T> m_dense;
    std::vector<Entity> m_dense_entities;
    std::vector<uint32_t> m_sparse;
};

// 实体组件注册表 (ECS Registry)
class Registry {
public:
    Registry() = default;

    Entity create_entity() {
        uint32_t idx = 0;
        if (!m_free_indices.empty()) {
            idx = m_free_indices.back();
            m_free_indices.pop_back();
        } else {
            idx = m_next_entity_id++;
            ensure_slot(idx);
            if (m_generations[idx] == 0) m_generations[idx] = 1;
        }
        m_alive[idx] = 1;
        Entity ent{idx, m_generations[idx]};
        m_active_entities.push_back(ent);
        return ent;
    }

    // 按指定实体句柄重建实体（供全实体级存档反序列化使用）
    Entity create_entity_with_id(Entity id) {
        if (id.is_null()) {
            return create_entity();
        }
        uint32_t gen = (id.generation == 0) ? 1u : id.generation;
        Entity normalized{id.index, gen};
        ensure_slot(normalized.index);
        m_generations[normalized.index] = gen;
        m_alive[normalized.index] = 1;
        std::erase(m_free_indices, normalized.index);

        if (std::find(m_active_entities.begin(), m_active_entities.end(), normalized) == m_active_entities.end()) {
            m_active_entities.push_back(normalized);
        }
        if (normalized.index >= m_next_entity_id) {
            m_next_entity_id = normalized.index + 1;
        }
        return normalized;
    }

    [[nodiscard]] bool is_alive(Entity entity) const {
        if (entity.is_null() || entity.index >= m_generations.size()) return false;
        return m_alive[entity.index] != 0 && m_generations[entity.index] == entity.generation;
    }

    void destroy_entity(Entity entity) {
        if (!is_alive(entity)) return;
        for (auto& [type, pool] : m_pools) {
            pool->remove(entity);
        }
        std::erase(m_active_entities, entity);
        m_alive[entity.index] = 0;
        uint32_t next_gen = m_generations[entity.index] + 1;
        if (next_gen == 0) next_gen = 1; // 避免回绕到 0（0 保留给 NULL_ENTITY）
        m_generations[entity.index] = next_gen;
        m_free_indices.push_back(entity.index);
    }

    // 清空全部实体与组件池，重置实体分配器与代际表
    void clear() {
        m_pools.clear();
        m_active_entities.clear();
        m_generations.clear();
        m_alive.clear();
        m_free_indices.clear();
        m_next_entity_id = 1;
    }

    [[nodiscard]] const std::vector<Entity>& active_entities() const {
        return m_active_entities;
    }

    [[nodiscard]] size_t entity_count() const {
        return m_active_entities.size();
    }

    [[nodiscard]] uint32_t next_entity_id() const {
        return m_next_entity_id;
    }

    void set_next_entity_id(uint32_t next_id) {
        if (next_id > m_next_entity_id) {
            m_next_entity_id = next_id;
            ensure_slot(next_id - 1);
        }
    }

    [[nodiscard]] const std::vector<uint32_t>& generations() const {
        return m_generations;
    }

    void restore_generations(const std::vector<uint32_t>& gens) {
        if (gens.size() > m_generations.size()) {
            m_generations.resize(gens.size(), 1);
            m_alive.resize(gens.size(), 0);
        }
        for (size_t i = 0; i < gens.size(); ++i) {
            if (gens[i] > m_generations[i]) {
                m_generations[i] = gens[i];
            }
        }
    }

    template <typename T, typename... Args>
    T& emplace(Entity entity, Args&&... args) {
        return get_or_create_pool<T>().emplace(entity, std::forward<Args>(args)...);
    }

    template <typename T>
    void remove(Entity entity) {
        get_or_create_pool<T>().remove(entity);
    }

    template <typename T>
    [[nodiscard]] bool has(Entity entity) {
        return is_alive(entity) && get_or_create_pool<T>().has(entity);
    }

    template <typename T>
    [[nodiscard]] T& get(Entity entity) {
        assert(is_alive(entity) && "Accessing component on dead/stale Entity!");
        return get_or_create_pool<T>().get(entity);
    }

    // 视图类：用于高效遍历同时拥有指定组件的实体集合
    template <typename... Comps>
    class MultiView {
    public:
        MultiView(Registry* reg) : m_reg(reg) {
            find_smallest_pool();
        }

        struct Iterator {
            Registry* reg;
            const std::vector<Entity>* primary_entities;
            size_t index;

            Iterator(Registry* r, const std::vector<Entity>* ents, size_t idx)
                : reg(r), primary_entities(ents), index(idx) {
                advance_to_valid();
            }

            void advance_to_valid() {
                if (!primary_entities) return;
                while (index < primary_entities->size()) {
                    Entity ent = (*primary_entities)[index];
                    if ((reg->has<Comps>(ent) && ...)) {
                        break;
                    }
                    index++;
                }
            }

            Iterator& operator++() {
                index++;
                advance_to_valid();
                return *this;
            }

            bool operator!=(const Iterator& other) const {
                return index != other.index;
            }

            auto operator*() const {
                Entity ent = (*primary_entities)[index];
                return std::tuple<Entity, Comps&...>(ent, reg->get<Comps>(ent)...);
            }
        };

        Iterator begin() {
            if (!m_primary_pool) return Iterator(m_reg, nullptr, 0);
            return Iterator(m_reg, &m_primary_pool->entities(), 0);
        }

        Iterator end() {
            if (!m_primary_pool) return Iterator(m_reg, nullptr, 0);
            return Iterator(m_reg, &m_primary_pool->entities(), m_primary_pool->entities().size());
        }

    private:
        void find_smallest_pool() {
            size_t min_size = std::numeric_limits<size_t>::max();
            auto check_pool = [&]<typename C>() {
                auto& pool = m_reg->get_or_create_pool<C>();
                if (pool.size() < min_size) {
                    min_size = pool.size();
                    m_primary_pool = &pool;
                }
            };
            (check_pool.template operator()<Comps>(), ...);
        }

        Registry* m_reg{nullptr};
        ISparsePool* m_primary_pool{nullptr};
    };

    template <typename... Comps>
    [[nodiscard]] MultiView<Comps...> view() {
        return MultiView<Comps...>(this);
    }

private:
    void ensure_slot(uint32_t idx) {
        if (idx >= m_generations.size()) {
            m_generations.resize(static_cast<size_t>(idx) + 1, 1);
            m_alive.resize(static_cast<size_t>(idx) + 1, 0);
        }
    }

    template <typename T>
    SparsePool<T>& get_or_create_pool() {
        std::type_index idx = typeid(T);
        auto it = m_pools.find(idx);
        if (it == m_pools.end()) {
            auto pool = std::make_unique<SparsePool<T>>();
            auto* raw = pool.get();
            m_pools[idx] = std::move(pool);
            return *raw;
        }
        return *static_cast<SparsePool<T>*>(it->second.get());
    }

    uint32_t m_next_entity_id{1};
    std::vector<uint32_t> m_generations;
    std::vector<uint8_t> m_alive;
    std::vector<uint32_t> m_free_indices;
    std::vector<Entity> m_active_entities;
    std::unordered_map<std::type_index, std::unique_ptr<ISparsePool>> m_pools;
};

} // namespace Malazan

namespace std {
template <>
struct hash<Malazan::Entity> {
    size_t operator()(const Malazan::Entity& e) const noexcept {
        return std::hash<uint64_t>{}(e.raw());
    }
};
} // namespace std
