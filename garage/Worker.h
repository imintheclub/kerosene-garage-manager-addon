#pragma once
#include "Garage.h"
#include <functional>
#include <memory>
#include <windows.h>

namespace rr {
struct Reply {
    Page page;
    std::optional<Record> vehicle;
    std::optional<Entry> collision;
    string error;
};
using Task=std::function<Reply(Store&)>;

// One outstanding operation. The only hand-off is a release/acquire on
// ready. Never call game or Kerosene APIs on a Windows pool thread.
class Worker {
    struct State {
        Store store;
        std::atomic<bool> stopping{},ready{};
        Reply response;
        explicit State(const fs::path& home) : store(home) {}
    };
    struct Job {
        std::shared_ptr<State> state;
        Task task;
        HMODULE module{};
    };
    std::shared_ptr<State> state;
    static void CALLBACK run(PTP_CALLBACK_INSTANCE instance,void* context) noexcept {
        std::unique_ptr<Job> job(static_cast<Job*>(context));
        if (job->module) FreeLibraryWhenCallbackReturns(instance,job->module);
        auto& s=*job->state;
        if (s.stopping) return;
        try { s.response=job->task(s.store); }
        catch(const fs::filesystem_error&) { s.response.error="Check garage paths and permissions, then Refresh."; }
        catch(const std::exception& ex) { s.response.error=ex.what(); }
        catch(...) { s.response.error="Garage operation failed."; }
        s.ready.store(true,std::memory_order_release);
    }
public:
    explicit Worker(const fs::path& home) : state(std::make_shared<State>(home)) {}
    // Never join a thread under Windows' loader lock. The callback holds
    // both the state and a module reference until its current write ends.
    ~Worker() { state->stopping=true; }
    bool submit(Task task) {
        std::unique_ptr<Job> job(new Job{state,std::move(task)});
#ifndef RR_SIMULATION
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(reinterpret_cast<uintptr_t>(&run)),&job->module)) return false;
#endif
        auto raw=job.release();
        if (TrySubmitThreadpoolCallback(run,raw,nullptr)) return true;
        job.reset(raw);
        if (job->module) FreeLibrary(job->module);
        return false;
    }
    Task refresh(Query q) {
        return [s=state,q](Store& db) {
            db.scan(&s->stopping);
            Reply r;
            if (!s->stopping) r.page=db.browse(q);
            return r;
        };
    }
    bool take(Reply& reply) {
        if (!state->ready.load(std::memory_order_acquire)) return false;
        reply=std::move(state->response);
        state->ready=false;
        return true;
    }
};
} // namespace rr
