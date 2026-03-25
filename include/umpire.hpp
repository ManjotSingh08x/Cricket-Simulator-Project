#ifndef UMPIRE_HPP
#define UMPIRE_HPP

#include "match_context.hpp"
#include <pthread.h>
#include <string>


class DeadlockDetector {
public:
    explicit DeadlockDetector(MatchContext* ctx, int interval_ms = 10);
    void start();
    void join();

private:
    MatchContext* ctx_;
    int           interval_ms_;
    pthread_t     tid_      = 0;
    bool          started_  = false;
    int           check_no_ = 0;   
    static void* threadEntry(void* arg);
    void         loop();
    void         runCheck();
};

#endif 
