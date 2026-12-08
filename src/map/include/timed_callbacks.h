#pragma once

#include <functional>
#include <mutex>
#include <list>
#include <chrono>
#include <memory>

#include "fire_once.h"
#include "network_thread_pool.h"

// Timers on the network thread pool for an EntitySystem. Their handlers run on
// the pool's threads, so they share a Life with their owner: a handler calls
// its callback and sets its next wait only while the owner lives, and the
// owner's destructor waits for one that is doing so. Without it a handler
// could still be running, or rescheduling its timer, while the EntitySystem and
// its timers were destroyed (heap corruption in the tests, which make and drop
// one every few milliseconds).
class TimedCallbacks {
    private:
        using Timer = asio::steady_timer;
        using error_code = asio::error_code;

        struct Life {
            std::mutex mutex;  // also guards timers
            bool alive = true;
        };

    public:
        struct Wrapper {
            Wrapper(std::weak_ptr<Timer> timer = std::weak_ptr<Timer>()) : timer(timer) {}

            void cancel() {
                if (auto tmp = timer.lock()) {
                    tmp->cancel();
                }
            }
            private:
                std::weak_ptr<Timer> timer;
        };

        TimedCallbacks() = default;
        TimedCallbacks(const TimedCallbacks&) = delete;
        TimedCallbacks& operator=(const TimedCallbacks&) = delete;

        ~TimedCallbacks() {
            std::lock_guard<std::mutex> guard(life->mutex);
            life->alive = false;
            for (auto& t : timers) t->cancel();
        }

        template <class Rep, class Period, class Func>
        Wrapper add_callback(const std::chrono::duration<Rep, Period>& timeout, Func&& callback) {
            static_assert(std::is_invocable_v<Func>, "timer functions should be void(*)()");
            auto& instance = Core::NetworkThreadPool::GetInstance();
            auto *io_context = instance.Get_IO_Service();
            auto t = std::make_shared<Timer>(*io_context, timeout);
            std::lock_guard<std::mutex> guard(life->mutex);
            timers.push_front(t);  // before taking begin(), which is then this timer
            t->async_wait([this, life = life, pos = timers.begin(), callback = std::forward<Func>(callback)](const error_code& error) mutable {
                std::lock_guard<std::mutex> guard(life->mutex);
                if (error == asio::error::operation_aborted || !life->alive) return;
                std::invoke(callback);
                timers.erase(pos);
            });
            return {t};
        }

        template <class Rep, class Period, class Func>
        Wrapper add_recurrent_callback(const std::chrono::duration<Rep, Period>& timeout, Func&& callback) {
            static_assert(std::is_invocable_v<Func>, "timer functions should be void(*)()");
            auto& instance = Core::NetworkThreadPool::GetInstance();
            auto *io_context = instance.Get_IO_Service();
            auto t = std::make_shared<Timer>(*io_context, timeout);
            std::lock_guard<std::mutex> guard(life->mutex);
            timers.push_front(t);
            wait(t, life, std::chrono::duration<Rep, Period>(timeout), std::forward<Func>(callback));
            return {t};
        }

    private:
        // The handler holds its timer weakly: the list owns it, so once the
        // owner is gone the timer goes too and its last wait ends aborted.
        template <class Rep, class Period, class Func>
        static void wait(const std::shared_ptr<Timer>& t, std::shared_ptr<Life> life,
                         std::chrono::duration<Rep, Period> timeout, Func callback) {
            t->async_wait([timer = std::weak_ptr<Timer>(t), life = std::move(life), timeout, callback = std::move(callback)](const error_code& error) mutable {
                std::lock_guard<std::mutex> guard(life->mutex);
                if (error == asio::error::operation_aborted || !life->alive) return;
                std::invoke(callback);
                if (auto t = timer.lock()) {
                    t->expires_at(t->expiry() + timeout);
                    wait(t, life, timeout, std::move(callback));
                }
            });
        }

        std::shared_ptr<Life> life = std::make_shared<Life>();
        std::list<std::shared_ptr<Timer>> timers;
};
