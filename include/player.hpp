#ifndef PLAYER_HPP
#define PLAYER_HPP

#include <string>
#include <vector>
#include <pthread.h>
#include "match_context.hpp"
using namespace std;

struct MatchContext;

enum class PlayerRole{ BATSMAN, BOWLER, ALL_ROUNDER, WICKETKEEPER};

struct BattingResult{
    BallData hit_ball;
    bool wicket;
    int hit_quarter;
    int runs_scored;   
};
struct PlayerStats{
    double fitness = 0.0;
    double catching_efficiency = 0.0;
    double clutch_factor = 0.0;
    double pressure_performance = 0.0;
    double batting = 0.0;
    double shot_selection = 0.0;
    double power_hitting = 0.0;
    double pace_skill = 0.0;
    double swing_skill = 0.0;
    double spin_skill = 0.0;
    double spin_quantity = 0.0;
    double line_accuracy = 0.0;
    double length_control = 0.0;
};

class Player{

protected:
    string name;
    PlayerRole role;
    double strike_rate;
    double avg;
    int expected_balls;
    int thread_priority;
    bool death_specialist;
    PlayerStats stats;
    
    pthread_t thread_id;
    MatchContext* context = nullptr;

    int fielding_quarter = -1;
    bool currently_bowling = false;
    bool striker = false;
    bool fielding_team = false;
    bool out = false;

    double wicket_prob_modifier = 1.0;
    int runs_scored = 0;
    int balls_faced = 0;

    DeadlockState* deadlock_state = nullptr;
    int deadlock_idx = -1;

    void deadlockReq(int res);
    void deadlockAcq(int res);
    void deadlockRel(int res);
    void deadlockCondWaitEnter(int res) { deadlockRel(res); }
    void deadlockCondWaitExit(int res)  { deadlockAcq(res); }

    static void* threadEntry(void* arg);
    virtual void threadLoop() = 0;
    void fielderThreadLoop();
    void batsmanThreadLoop();

    BallData calculateBowling(const PlayerStats& bowler_stats);
    BattingResult calculateBatting(const BallData& incoming_ball, const PlayerStats& batter_stats);
    bool calculateFielding(const BallData& hit_ball, const PlayerStats& fielder_stats, int hit_quarter, int fielding_quarter);

public:
    Player(const string& name, PlayerRole role, double strike_rate, double avg,
        int expected_balls, int thread_priority, bool death_specialist, const PlayerStats& stats);
    
    virtual ~Player() = default;

    string getName() const;
    PlayerRole getRole() const;
    double getStrikeRate() const;
    double getAvg() const;
    int getExpectedBalls() const;
    int getThreadPriority() const;
    bool deathSpecialist() const;
    bool Out() const;
    const PlayerStats& getStats() const;

    void setName(const std::string& name);
    void setPriority(int priority);

    void addRuns(int runs);
    void addBall();
    int  getRunsScored() const;
    int  getBallsFaced() const;

    void setContext(MatchContext* ctx);
    void setDeadlockState(DeadlockState* deadlock_state);
    void setFieldingQuarter(int quarter);
    void setCurrentlyBowling(bool status);
    void setStriker(bool status);
    void setFieldingTeam(bool status);
    void setOut(bool o);
    void setWicketProbModifier(double modifier);
    void startThread();
    void joinThread();

    virtual void play() = 0;
};

class Batsman : public Player{
private:

protected:
    void threadLoop() override;

public:
    Batsman(const std::string& name, double strike_rate, double avg,
        int expected_balls, int thread_priority, bool death_specialist, const PlayerStats& stats);

    void play() override;
};

class Bowler : public Player {
private:
    double economy;
    int max_overs;
    int overs_bowled = 0;
    int runs_conceded = 0;
    int wickets_taken = 0;

protected:
    void threadLoop() override;

public:
    Bowler(const string& name, PlayerRole role, double strike_rate, double avg,
           int expected_balls, double economy, int max_overs,
           int thread_priority, bool death_specialist, const PlayerStats& stats);

    double getEconomy() const;
    int getMaxOvers() const;
    int getOversBowled() const;
    int getRunsConceded() const;
    int getWicketsTaken() const;

    void addOverBowled(int runs_in_over);
    void addWicket();

    void play() override;
};

#endif
