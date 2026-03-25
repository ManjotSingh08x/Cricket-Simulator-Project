#include "umpire.hpp"
#include "player.hpp"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <time.h>
#include <vector>

static const char* const RES_NAMES[DeadlockState::NUM_RESOURCES] = {
    "pitch_mutex",
    "field_mutex",
    "roster_mutex"
};

DeadlockDetector::DeadlockDetector(MatchContext* ctx, int interval_ms)
    : ctx_(ctx), interval_ms_(interval_ms) {}

void DeadlockDetector::start() {
    ctx_->dd.active = true;
    started_ = (pthread_create(&tid_, nullptr, threadEntry, this) == 0);
}

void DeadlockDetector::join() {
    if (started_) {
        pthread_join(tid_, nullptr);
        started_ = false;
    }
}

void* DeadlockDetector::threadEntry(void* arg) {
    static_cast<DeadlockDetector*>(arg)->loop();
    return nullptr;
}

void DeadlockDetector::loop() {
    struct timespec ts;
    ts.tv_sec  = interval_ms_ / 1000;
    ts.tv_nsec = static_cast<long>(interval_ms_ % 1000) * 1'000'000L;

    while (ctx_->dd.active) {
        nanosleep(&ts, nullptr);
        if (!ctx_->dd.active) break;
        runCheck();
    }
}

// Evaluates system state against Banker's Algorithm criteria.
void DeadlockDetector::runCheck() {
    DeadlockState& dd = ctx_->dd;
    ++check_no_;

    int n = 0;
    DeadlockState::ThreadInfo tinfo[DeadlockState::MAX_THREADS];
    pthread_mutex_lock(&dd.reg_mutex);
    n = dd.num_threads;
    std::memcpy(tinfo, dd.threads, sizeof(tinfo));
    pthread_mutex_unlock(&dd.reg_mutex);

    if (n == 0) return;

    // Capture Allocation and Request matrices to analyze current resource holds and waits.
    int alloc  [DeadlockState::MAX_THREADS][DeadlockState::NUM_RESOURCES];
    int request[DeadlockState::MAX_THREADS][DeadlockState::NUM_RESOURCES];
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j) {
            alloc  [i][j] = dd.alloc  [i][j];
            request[i][j] = dd.request[i][j];
        }

    int avail[DeadlockState::NUM_RESOURCES];
    for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j) {
        avail[j] = 1;
        for (int i = 0; i < n; ++i)
            avail[j] -= alloc[i][j];
        if (avail[j] < 0) avail[j] = 0;
    }

    int  Work  [DeadlockState::NUM_RESOURCES];
    bool Finish[DeadlockState::MAX_THREADS] = {};

    std::memcpy(Work, avail, sizeof(avail));

    for (int i = 0; i < n; ++i) {
        bool any = false;
        for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
            if (alloc[i][j]) { any = true; break; }
        Finish[i] = !any;
    }

    bool progress = true;
    while (progress) {
        progress = false;
        for (int i = 0; i < n; ++i) {
            if (Finish[i]) continue;
            bool fits = true;
            for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
                if (request[i][j] > Work[j]) { fits = false; break; }
            if (fits) {
                for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
                    Work[j] += alloc[i][j];
                Finish[i] = true;
                progress  = true;
            }
        }
    }

    std::vector<int> deadlocked;
    for (int i = 0; i < n; ++i)
        if (!Finish[i]) deadlocked.push_back(i);
    bool is_deadlock = !deadlocked.empty();

    // Record system state and diagnostic data for post-mortem analysis.
    std::ofstream log("logs/deadlock_log.txt", std::ios::app);
    if (!log.is_open()) {
        std::cerr << "Umpire System Error: Cannot open logs/deadlock_log.txt\n";
        return;
    }

    log << "\n[CHECK #" << check_no_ << "]  threads=" << n
        << "  Available: [";
    for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
        log << RES_NAMES[j] << "=" << avail[j]
            << (j + 1 < DeadlockState::NUM_RESOURCES ? ", " : "");
    log << "]\n";

    log << "  Resource holders: ";
    for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j) {
        log << RES_NAMES[j] << "=";
        bool found = false;
        for (int i = 0; i < n; ++i) {
            if (alloc[i][j]) {
                log << "[" << tinfo[i].type << " \"" << tinfo[i].name << "\"]";
                found = true;
                break;
            }
        }
        if (!found) log << "(none)";
        if (j + 1 < DeadlockState::NUM_RESOURCES) log << "  ";
    }
    log << "\n";

    if (!is_deadlock) {
        log << "  Result: No deadlock detected.\n";
        log.close();
        return;
    }

    log << "  Result: *** DEADLOCK DETECTED ***\n\n";
    log << "  Deadlocked threads:\n";
    for (int i : deadlocked)
        log << "    [" << i << "] " << tinfo[i].type
            << " \"" << tinfo[i].name << "\""
            << "  tid=" << tinfo[i].tid << "\n";

    auto print_header = [&]() {
        log << std::left << "    " << std::setw(35) << "Thread"
            << std::right;
        for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
            log << std::setw(14) << RES_NAMES[j];
        log << "\n";
        log << "    " << std::string(35 + 14 * DeadlockState::NUM_RESOURCES, '-') << "\n";
    };

    log << "\n  Allocation matrix (1 = thread currently holds resource):\n";
    print_header();
    for (int i = 0; i < n; ++i) {
        std::string label = std::string("[") + std::to_string(i) + "] "
                          + tinfo[i].type + " \"" + tinfo[i].name + "\"";
        log << "    " << std::left << std::setw(35) << label << std::right;
        for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
            log << std::setw(14) << alloc[i][j];
        log << "\n";
    }

    log << "\n  Request matrix (1 = thread is waiting to acquire resource):\n";
    print_header();
    for (int i = 0; i < n; ++i) {
        std::string label = std::string("[") + std::to_string(i) + "] "
                          + tinfo[i].type + " \"" + tinfo[i].name + "\"";
        log << "    " << std::left << std::setw(35) << label << std::right;
        for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
            log << std::setw(14) << request[i][j];
        log << "\n";
    }

    log << "\n  Available vector at time of detection:\n    [";
    for (int j = 0; j < DeadlockState::NUM_RESOURCES; ++j)
        log << RES_NAMES[j] << "=" << avail[j]
            << (j + 1 < DeadlockState::NUM_RESOURCES ? ", " : "");
    log << "]\n";
    log.flush();
    log.close();

    std::cerr << "Umpire System Alert: DEADLOCK DETECTED at check #" << check_no_
              << " - refer to logs/deadlock_log.txt for matrix state.\n";

    //Execute non-blocking broadcast to wake deadlocked threads and cancel process.
    dd.active           = false;
    ctx_->match_active  = false;

    if (pthread_mutex_trylock(&ctx_->pitch_mutex) == 0) {
        pthread_cond_broadcast(&ctx_->pitch_cv);
        pthread_mutex_unlock(&ctx_->pitch_mutex);
    }
    if (pthread_mutex_trylock(&ctx_->field_mutex) == 0) {
        pthread_cond_broadcast(&ctx_->field_cv);
        pthread_cond_broadcast(&ctx_->umpire_cv);
        pthread_mutex_unlock(&ctx_->field_mutex);
    }
    if (pthread_mutex_trylock(&ctx_->roster_mutex) == 0) {
        pthread_cond_broadcast(&ctx_->roster_cv);
        pthread_mutex_unlock(&ctx_->roster_mutex);
    }

    for (int i = 0; i < n; ++i)
        if (tinfo[i].tid != 0)
            pthread_cancel(tinfo[i].tid);

    struct timespec wait = {0, 200'000'000L};
    nanosleep(&wait, nullptr);

    exit(1);
}