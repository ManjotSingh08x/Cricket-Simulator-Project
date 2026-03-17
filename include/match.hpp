#ifndef MATCH_HPP
#define MATCH_HPP

#include "player.hpp"
#include <vector>
#include <string>
#include <memory>

class Match {
private:
    std::vector<Player*> india_team;
    std::vector<Player*> australia_team;

    std::vector<Player*> batting_team;
    std::vector<Player*> bowling_team;
    std::string batting_team_name;
    std::string bowling_team_name;

    int current_over = 0;
    int current_ball = 0;
    int total_runs = 0;
    int wickets = 0;
    int target_overs = 20;

    Batsman* current_batsman = nullptr;
    Batsman* striker = nullptr;
    Batsman* non_striker = nullptr;
    Bowler* current_bowler = nullptr;

public:
    Match();
    ~Match();

    bool start(const std::string& india_path = "stats/india.txt",
               const std::string& australia_path = "stats/australia.txt");
    bool toss();
    bool run(int num_overs = 20);

    const std::vector<Player*>& getBattingTeam() const;
    const std::vector<Player*>& getBowlingTeam() const;
    std::string getBattingTeamName() const;
    std::string getBowlingTeamName() const;
    int getCurrentOver() const;
    int getCurrentBall() const;
    int getTotalRuns() const;
    int getWickets() const;

private:
    void simulateBall();
    void cleanup();
};

#endif
