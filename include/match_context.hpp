#ifndef MATCH_CONTEXT_HPP
#define MATCH_CONTEXT_HPP
#include <cstring>
#include <pthread.h>

struct DeadlockState {
    static constexpr int MAX_THREADS   = 24;
    static constexpr int NUM_RESOURCES = 3;
    static constexpr int RES_PITCH  = 0;
    static constexpr int RES_FIELD  = 1;
    static constexpr int RES_ROSTER = 2;

    struct ThreadInfo {
        pthread_t tid  = 0;
        char      name[48] = {};
        char      type[16] = {}; 
    };

    pthread_mutex_t reg_mutex;           
    int             num_threads = 0;
    ThreadInfo      threads[MAX_THREADS];

    int alloc  [MAX_THREADS][NUM_RESOURCES];
    int request[MAX_THREADS][NUM_RESOURCES];

    volatile bool active = false; 

    DeadlockState() {
        pthread_mutex_init(&reg_mutex, nullptr);
        std::memset(alloc,   0, sizeof(alloc));
        std::memset(request, 0, sizeof(request));
    }
    ~DeadlockState() {
        pthread_mutex_destroy(&reg_mutex);
    }

    int registerThread(const char* tname, const char* ttype) {
        pthread_mutex_lock(&reg_mutex);
        int idx = -1;
        if (num_threads < MAX_THREADS) {
            idx = num_threads++;
            threads[idx].tid = pthread_self();
            std::strncpy(threads[idx].name, tname, sizeof(threads[idx].name) - 1);
            threads[idx].name[sizeof(threads[idx].name) - 1] = '\0';
            std::strncpy(threads[idx].type, ttype, sizeof(threads[idx].type) - 1);
            threads[idx].type[sizeof(threads[idx].type) - 1] = '\0';
        }
        pthread_mutex_unlock(&reg_mutex);
        return idx;
    }
};
struct BallData {
    double speed = 0.0;
    double swing = 0.0;
    double spin  = 0.0;
    bool   is_wide = false;
};

struct MatchContext {
    pthread_mutex_t pitch_mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t pitch_cv = PTHREAD_COND_INITIALIZER;

    BallData current_ball;
    bool bowler_turn = false;
    bool ball_delivered = false;

    pthread_mutex_t field_mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t field_cv = PTHREAD_COND_INITIALIZER;
    pthread_cond_t umpire_cv = PTHREAD_COND_INITIALIZER;
    pthread_mutex_t roster_mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t roster_cv = PTHREAD_COND_INITIALIZER;

    bool ball_in_air = false;
    bool ball_dead = false;
    int hit_quarter = -1;
    int fielders_pending = 0;
    int fielders_ready = 10;

    int runs_scored_this_ball = 0;
    bool is_wicket_this_ball = false;
    bool is_caught_this_ball = false;
    bool match_active = true;
    DeadlockState dd;
};

#endif // MATCH_CONTEXT_HPP