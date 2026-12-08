#pragma once

#include <functional>
#include <chrono>
#include <queue>
#include <unordered_map>
#include <mutex>
#include <string>
#include <future>

#include "entity.h"
#include "dataconsts.h"
#include "logconsole.h"
#include "mwsrqueue.h"
#include "fire_once.h"
#include "id_manager.h"
#include "components/item.h"
#include "components/player_spawn.h"
#include "components/basic_info.h"
#include "itemdb.h"
#include "game_data.h"
#include "timed_callbacks.h"
#include "packet_dispatcher.h"
#include "nearby.h"
#include "outbox.h"
#include "lua_loader.h"

using namespace std::chrono_literals;

class CMapClient;
class CMapServer;

class EntitySystem {
    public:
        // An empty lua_script loads no Lua (tests); server may be null when
        // nothing is sent to other servers.
        EntitySystem(uint16_t map_id, CMapServer* server, std::shared_ptr<const GameData> data,
                     const std::string& lua_script, std::chrono::milliseconds maxTimePerUpdate = 50ms);
        EntitySystem(const EntitySystem&) = delete;
        EntitySystem(EntitySystem&&) = default;
        ~EntitySystem() = default;

        void run();
        void stop();
        // Everything walking goes dt on toward its destination, or arrives.
        void move_walkers(std::chrono::milliseconds dt);

        // Systems run on the registry. Its context holds the srv_data every
        // map shares and the outbox (outbox.h), which run() sends after each task.
        Registry& registry() { return registry_; }
        const Registry& registry() const { return registry_; }
        const GameData& game_data() const { return *registry_.ctx<std::shared_ptr<const GameData>>(); }
    
        uint16_t get_free_id();

        bool dispatch_packet(Entity entity, std::unique_ptr<RoseCommon::CRosePacket>&& packet);

        template <typename T>
        void register_dispatcher(std::function<void(EntitySystem&, Entity, const T&)>&& func);
        // For packets of `type` read as T (one the client sends under
        // another's number).
        template <typename T>
        void register_dispatcher(RoseCommon::ePacketType type, std::function<void(EntitySystem&, Entity, const T&)>&& func);

        template <typename Func>
        void add_task(Func&& task);
    
        bool is_valid(Entity entity) const;

        std::future<Entity> load_character(uint32_t charId, uint16_t access_level, uint32_t sessionId, std::weak_ptr<CMapClient> client);
        void save_character(Entity);

        Entity load_item(uint8_t type, uint16_t id, Component::Item);
        void save_item(Entity item, Entity owner) const;
        Entity create_item(uint8_t type, uint16_t id, uint32_t count = 1, uint8_t itemRefine = 0, uint8_t itemDura = 70, uint8_t itemSocket = 0);
        Entity create_zuly(int64_t zuly);

        Entity create_npc(int quest_id, int npc_id, int map_id, float x, float y, float z, float angle);
        // An event object of this map (CObjEVENT), from zone_data.json.
        Entity create_event_object(uint16_t map_id, const GameData::EventObject& row);
        // The townspeople's quest variables: read back when the map starts,
        // those changed saved every five minutes and when it stops.
        void load_npc_vars();
        void save_npc_vars();
        Entity create_warpgate(std::string alias, int id, int dest_map_id, float dest_x, float dest_y, float dest_z, float min_x, float min_y, float min_z, float max_x, float max_y, float max_z);
        Entity create_spawner(std::string alias, int mob_id, int mob_count, int limit, int interval, int range, int map_id, float x, float y, float z);
        Entity create_mob(Entity spawner);
        // Runs a monster's AI script once it is shown: from its NPC row's AI type.
        void awaken(Entity mob);
        // A monster of `mob_id` at (x, y) that no spawn point owns, made
        // ready by `prepare` (if any), then shown to those near; null when
        // there is no such monster.
        Entity spawn_mob(uint16_t mob_id, uint16_t map, float x, float y,
                         const std::function<void(Registry&, Entity)>& prepare = {});
        // NPC `npc_id`'s row from the Lua scripts; null for none.
        std::shared_ptr<LuaData> npc_data(uint16_t npc_id) const { return lua_loader.get_data(npc_id).lock(); }
        Entity create_player_spawn(Component::PlayerSpawn::Type type, int map_id, float x, float y);
        

        template <typename T>
        const T& get_component(Entity entity) const;
        template <typename T>
        T& get_component(Entity entity);
        template <typename T>
        const T* try_get_component(Entity entity) const;
        template <typename T>
        T* try_get_component(Entity entity);
        template <typename T>
        void remove_component(Entity entity);
        template <typename T>
        T& add_component(Entity entity);
        template <typename T>
        void add_component(Entity entity, T&& comp);
        template <typename T>
        T& add_or_replace_component(Entity entity);
        template <typename T>
        bool has_component(Entity entity) const;
    
        template <typename T>
        auto item_to_equipped(Entity entity) const;
        template <typename T>
        auto item_to_header(Entity entity) const;
        template <typename T>
        auto item_to_data(Entity entity) const;
        template <typename T>
        auto item_to_item(Entity entity) const;

        void send_map(const RoseCommon::CRosePacket& packet) const;
        void send_nearby(Entity entity, const RoseCommon::CRosePacket& packet) const;
        void send_nearby_except_me(Entity entity, const RoseCommon::CRosePacket& packet) const;
        void send_to(Entity entity, const RoseCommon::CRosePacket& packet, bool force = false) const;

        void send_to_entity(Entity entity, Entity other) const;

        void send_to_maps(const RoseCommon::CRosePacket& packet, const std::vector<uint16_t>& maps) const;
        void send_to_char_server(const RoseCommon::CRosePacket& packet, uint32_t charId) const;
        void send_to_chars(const RoseCommon::CRosePacket& packet, const std::vector<std::string>& chars) const;

        void delete_entity(Entity entity);

        void update_position(Entity entity, float x, float y);
        void teleport_entity(Entity entity, float x, float y, uint16_t map_id);
        // Out of everyone's view (a loaded player whose client is not on the
        // map yet): moves change nobody's view until enter_view.
        void out_of_view(Entity entity);
        // Out of view, and those who saw it are told to remove it.
        void leave_view(Entity entity);
        // Back in view, when its client asks for the map: whether it was out
        // (then the map request announces it, once).
        bool enter_view(Entity entity);
    
        // returns a sorted vector
        std::vector<Entity> get_nearby(Entity entity) const;
    
        Entity get_entity_from_name(const std::string& name) const;
        Entity get_entity_from_id(uint16_t id) const;
        // The object `id` names for `viewer`'s client: only on its map and in
        // its sight (the client knows of nothing further off), else null.
        Entity get_entity_in_view(Entity viewer, uint16_t id) const;

        uint32_t get_world_time() const;

        template <class Rep, class Period>
        TimedCallbacks::Wrapper add_timer(const std::chrono::duration<Rep, Period>& timeout, Core::fire_once<void(EntitySystem&)>&& callback);
        template <class Rep, class Period>
        TimedCallbacks::Wrapper add_recurrent_timer(const std::chrono::duration<Rep, Period>& timeout, std::function<void(EntitySystem&)> callback);

        template <typename... Components>
        auto get_entities_with_components();
        
        bool is_loading() const { return loading; }

    private:
        // Sends and clears what systems put in the outbox.
        void send_outbox();
        void register_name(Registry&, Entity entity);
        void unregister_name(Registry&, Entity entity);
        void remove_object(Registry&, Entity entity);
        void remove_spawner(Registry&, Entity entity);
    
        bool loading;
        std::chrono::steady_clock::time_point prevTime;
        Core::MWSRQueue<std::deque<Core::fire_once<void(EntitySystem&)>>> work_queue;
        std::unordered_map<std::string, Entity> name_to_entity;
        std::unordered_map<uint16_t, Entity> id_to_entity;
        Registry registry_;
        std::shared_ptr<spdlog::logger> logger;
        std::chrono::milliseconds maxTimePerUpdate;
        std::recursive_mutex access;
        IdManager idManager;
        TimedCallbacks timers;
        RoseCommon::PacketDispatcher<EntitySystem&, Entity> dispatcher;
        Nearby nearby;
        LuaLoader lua_loader;
        Entity create_mob(uint16_t mob_id, uint16_t map, float x, float y, uint16_t z);
        CMapServer *server;
};


// ----------------------------- template implementations ----------------------------------
template <typename T>
void EntitySystem::register_dispatcher(std::function<void(EntitySystem&, Entity, const T&)>&& func) {
    register_dispatcher(T::PACKET_ID, std::move(func));
}

template <typename T>
void EntitySystem::register_dispatcher(RoseCommon::ePacketType type, std::function<void(EntitySystem&, Entity, const T&)>&& func) {
    dispatcher.add_dispatcher(type, std::function{
        [func = std::move(func)](const T& packet, EntitySystem& es, Entity en) mutable {
            func(es, en, packet);
    }});
}

template <typename Func>
void EntitySystem::add_task(Func&& task) {
    static_assert(std::is_invocable_v<Func, EntitySystem&>, "task should be of the form void(*)(EntitySystem&)");
    work_queue.push_back(std::forward<Func>(task));
}

template <typename T>
const T& EntitySystem::get_component(Entity entity) const {
    return registry_.get<T>(entity);
}
    
template <typename T>
T& EntitySystem::get_component(Entity entity) {
    return registry_.get<T>(entity);
}

template <typename T>
const T* EntitySystem::try_get_component(Entity entity) const {
    // nullptr, too, for an id that is gone or was never there (null)
    return registry_.valid(entity) ? registry_.try_get<T>(entity) : nullptr;
}
    
template <typename T>
T* EntitySystem::try_get_component(Entity entity) {
    // nullptr, too, for an id that is gone or was never there (null)
    return registry_.valid(entity) ? registry_.try_get<T>(entity) : nullptr;
}
        
template <typename T>
void EntitySystem::remove_component(Entity entity) {
    if (has_component<T>(entity)) {
        registry_.remove<T>(entity);
    }
}
    
template <typename T>
T& EntitySystem::add_component(Entity entity) {
    return registry_.emplace<T>(entity);
}

template <typename T>
void EntitySystem::add_component(Entity entity, T&& comp) {
    registry_.emplace<T>(entity, std::forward<T>(comp));
}

template <typename T>
T& EntitySystem::add_or_replace_component(Entity entity) {
    return registry_.emplace_or_replace<T>(entity);
}

template <typename T>
bool EntitySystem::has_component(Entity entity) const {
    return registry_.valid(entity) && registry_.all_of<T>(entity);
}
    
template <typename T>
auto EntitySystem::item_to_equipped(Entity entity) const {
    if (entity == entt::null) {
        return typename T::EquippedItem{};
    }
    const auto& item = get_component<Component::Item>(entity);
    const auto& data = get_component<RoseCommon::ItemDef>(entity);

    typename T::EquippedItem itemPacket;
    itemPacket.set_id(data.id);
    itemPacket.set_gem_opt(item.gemOpt);
    itemPacket.set_socket(item.hasSocket);
    itemPacket.set_grade(item.refine);
    return itemPacket;
}
    
template <typename T>
auto EntitySystem::item_to_header(Entity entity) const {
    if (entity == entt::null) {
        return typename T::Header{};
    }
    const auto& item = get_component<Component::Item>(entity);
    const auto* data = try_get_component<RoseCommon::ItemDef>(entity);
        
    typename T::Header header;
    header.set_isCreated(item.isCreated);
    if (data) {
        header.set_id(data->id);
        header.set_type(RoseCommon::to_underlying(data->type));
    } else {
        header.set_id(0);
        header.set_type(RoseCommon::to_underlying(RoseCommon::ItemType::ZULY));
    }
        
    return header;
}
    
template <typename T>
auto EntitySystem::item_to_data(Entity entity) const {
    if (entity == entt::null) {
        return typename T::Data{};
    }
    const auto& item = get_component<Component::Item>(entity);
    const auto* itemDef = try_get_component<RoseCommon::ItemDef>(entity);
        
    typename T::Data data;
    if (!itemDef || itemDef->is_stackable) {
        data.set_count(item.count);
    } else {
        data.set_refine(item.refine);
        data.set_isAppraised(item.isAppraised);
        data.set_hasSocket(item.hasSocket);
        data.set_life(item.life);
        data.set_durability(item.durability);
        data.set_gem_opt(item.gemOpt);
    }
    return data;
}
    
template <typename T>
auto EntitySystem::item_to_item(Entity entity) const {
    typename T::Item item{};
    if (entity == entt::null) {
        return item;
    }
    item.set_header(item_to_header<T>(entity));
    item.set_data(item_to_data<T>(entity));
    return item;
}

template <class Rep, class Period>
TimedCallbacks::Wrapper EntitySystem::add_timer(const std::chrono::duration<Rep, Period>& timeout, Core::fire_once<void(EntitySystem&)>&& callback) {
    return timers.add_callback(timeout, [this, callback = std::move(callback)]() mutable {
        add_task(std::move(callback));
    });
}

template <class Rep, class Period>
TimedCallbacks::Wrapper EntitySystem::add_recurrent_timer(const std::chrono::duration<Rep, Period>& timeout, std::function<void(EntitySystem&)> callback) {
    return timers.add_recurrent_callback(timeout, [this, callback = std::move(callback)]() mutable {
        add_task(callback);
    });
}

template <typename... Components>
auto EntitySystem::get_entities_with_components() {
    return registry_.view<Components...>();
}
