#pragma once

#include "port/set_runtime.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace port::stage_session {
struct SummaryData {
    int stage_id = 0;
    std::uint8_t team = 0, leader_history_head = 0;
    set_runtime::Vec3 leader_position;
    std::uint64_t frames = 0, requests = 0, creations = 0, retirements = 0, object_execs = 0;
    std::size_t imported_slots = 0, live_objects = 0; // Live after the last frame, before shutdown.
    bool shutdown_clean = false;
};

// One fresh single-team action stage. Owns the task tree and the SET context
// for the lifetime of the host's frame loop.
class Session final {
public:
    static std::unique_ptr<Session> Open(const std::filesystem::path& prefix, std::uint8_t team);
    void Tick();
    void Close();
    const SummaryData& Summary() const noexcept { return summary_; }
private:
    Session() = default;
    SummaryData summary_;
    set_runtime::Vec3 leader_position_;
    std::unique_ptr<set_runtime::StageSetRuntime> set_;
    tasks::TaskRuntime tasks_; // Destroy tasks before their stage.
};
} // namespace port::stage_session
