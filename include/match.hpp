#ifndef MATCH_HPP
#define MATCH_HPP

#include "player.hpp"
#include "match_context.hpp"
#include "scheduler.hpp"
#include <memory>
#include <set>
#include <string>
#include <vector>

enum class MatchIntensity { NORMAL, HIGH };

static constexpr int DEATH_OVERS_THRESHOLD = 3;

// 1. Data structures for tracking match phases and logging thread-level pitch acquisitions
struct PitchBallEvent {
    int  total_ball;        
    int  over;              
    int  ball_in_over;      
    std::string bowler;
    std::string batsman;
    bool is_wide;
    int  runs;
    bool is_wicket;
    bool is_caught;
};

class Match {
private:
    // 2. Core match state and concurrency context
    std::vector<Player*> india_team;
    std::vector<Player*> england_team;
    std::vector<Player*> batting_team;
    std::vector<Player*> bowling_team;
    std::string batting_team_name;
    std::string bowling_team_name;

    int current_over = 0;
    int current_ball = 0;
    int total_runs   = 0;
    int wickets      = 0;
    int target_overs = 20;
    int total_balls  = 0;   

    MatchIntensity match_intensity = MatchIntensity::NORMAL;

    Player* striker      = nullptr;
    Player* non_striker  = nullptr;
    Bowler* current_bowler = nullptr;

    MatchContext context;

    std::unique_ptr<BattingScheduler> scheduler;
    std::set<std::string> batted_set;

    std::vector<PitchBallEvent> pitch_events;

    void simulateBall();
    void cleanup();

    void maybeRecordBatStart(Player* p);
    void savePitchGanttChart(const std::string& filepath, SchedulerMode mode) const;

public:
    Match();
    ~Match();

    bool start(const std::string& india_path  = "stats/india.txt",
               const std::string& england_path = "stats/england.txt");

    bool toss(const std::string& force_batting_team = "");

    // 3. Main execution loop: initializes threads, acts as the synchronization umpire, and logs outcomes
    bool run(int num_overs = 20, SchedulerMode mode = SchedulerMode::FCFS);

    void setBattingOrder(const std::vector<int>& new_indices);
    void setBowlingOrder(const std::vector<int>& new_indices);

    const std::vector<Player*>& getBattingTeam()  const;
    const std::vector<Player*>& getBowlingTeam()  const;
    std::string getBattingTeamName() const;
    std::string getBowlingTeamName() const;
    int getCurrentOver() const;
    int getCurrentBall() const;
    int getTotalRuns()   const;
    int getWickets()     const;

    const BattingScheduler* getScheduler() const { return scheduler.get(); }
};

#endif // MATCH_HPP