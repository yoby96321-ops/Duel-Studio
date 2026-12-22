#pragma once
#include "network.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace ygo {
class StudioRoomReturn {
public:
    struct Room {
        CTOS_CreateGame packet;
        std::wstring password;
        uint16_t port;
    };
    struct Request {
        Room room;
        std::wstring deck;
        bool observer;
        uint64_t earliest;
        uint64_t deadline;
    };
    void remember(const CTOS_CreateGame& info, std::wstring pass,uint16_t port) {
        std::lock_guard<std::mutex> lock(m);
        last=Room{info,std::move(pass),port};
        pending.reset();
        restoreObserver.store(false);
    }
    bool queue(bool local,uint16_t port,std::wstring deck,bool observer,uint64_t now) {
        std::lock_guard<std::mutex> lock(m);
        if(!local || !last || !port || last->port!=port) return false;
        pending=Request{*last,std::move(deck),observer,now+180,now+5500};
        return true;
    }
    std::optional<Request> request() {
        std::lock_guard<std::mutex> lock(m);
        return pending;
    }
    void postpone(uint64_t now) {
        std::lock_guard<std::mutex> lock(m);
        if(pending) pending->earliest=now+170;
    }
    void cancel() {
        std::lock_guard<std::mutex> lock(m);
        pending.reset(); retryPacket.reset();
        restoreObserver.store(false);
    }
    void prepare(const Request& data) {
        std::lock_guard<std::mutex> lock(m);
        retryPacket=data.room;
        restoreObserver.store(data.observer);
    }
    void abandonConnection() {
        std::lock_guard<std::mutex> lock(m);
        retryPacket.reset();
        restoreObserver.store(false);
    }
    void started() {
        std::lock_guard<std::mutex> lock(m);
        pending.reset();
    }
    std::optional<Room> consume(uint16_t port) {
        std::lock_guard<std::mutex> lock(m);
        if(!retryPacket || port!=retryPacket->port)return std::nullopt;
        return std::exchange(retryPacket,std::nullopt);
    }
    bool observerAfterJoin() { return restoreObserver.exchange(false); }
private:
    std::mutex m;
    std::optional<Room> last;
    std::optional<Request> pending;
    std::optional<Room> retryPacket;
    std::atomic<bool> restoreObserver{false};
};
inline StudioRoomReturn studioRoomReturn;
}
