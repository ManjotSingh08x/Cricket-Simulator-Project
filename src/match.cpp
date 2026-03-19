#include "match.hpp"
#include "loader.hpp"
#include <iostream>
#include <cstdlib>
#include <ctime>
#include <random>

Match::Match() {
}

Match::~Match() {
    cleanup();
}

bool Match::start(const std::string& india_path, const std::string& england_path) {
    bool india_loaded = TeamLoader::load(india_path, india_team);
    bool england_loaded = TeamLoader::load(england_path, england_team);

    if (!india_loaded || !england_loaded) {
        std::cerr << "Error: Failed to load one or both teams" << std::endl;
        return false;
    }

    return true;
}

bool Match::toss() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 1);

    int toss_result = dis(gen);

    if (toss_result == 0) {
        batting_team = india_team;
        bowling_team = england_team;
        batting_team_name = "India";
        bowling_team_name = "england";
    } else {
        batting_team = england_team;
        bowling_team = india_team;
        batting_team_name = "england";
        bowling_team_name = "India";
    }

    return true;
}

bool Match::run(int num_overs) {
    target_overs = num_overs;
    total_runs = 0;
    wickets = 0;
    current_over = 0;
    current_ball = 0;

    if (batting_team.size() >= 2) {
        striker = dynamic_cast<Batsman*>(batting_team[0]);
        non_striker = dynamic_cast<Batsman*>(batting_team[1]);
    } else {
        std::cerr << "Error: Not enough batsmen in batting team" << std::endl;
        return false;
    }

    current_bowler = dynamic_cast<Bowler*>(bowling_team[0]);
    if (current_bowler == nullptr) {
        for (auto player : bowling_team) {
            if (player->getRole() == PlayerRole::BOWLER) {
                current_bowler = dynamic_cast<Bowler*>(player);
                break;
            }
        }
    }

    if (current_bowler == nullptr) {
        std::cerr << "Error: No bowlers in bowling team" << std::endl;
        return false;
    }

    while (current_over < target_overs && wickets < 10) {
        for (int ball = 0; ball < 6 && current_over < target_overs && wickets < 10; ++ball) {
            simulateBall();
            current_ball++;
        }

        current_over++;
        current_ball = 0;
    }

    return true;
}

void Match::simulateBall() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> outcome_dis(0, 10);

    int outcome = outcome_dis(gen);

    if (outcome == 0) {
        wickets++;
    } else if (outcome <= 3) {
        total_runs += 1;
        striker->addRuns(1);
        std::swap(striker, non_striker);
    } else if (outcome <= 6) {
        total_runs += 2;
        striker->addRuns(2);
    } else if (outcome == 7) {
        total_runs += 4;
        striker->addRuns(4);
    } else if (outcome == 8) {
        total_runs += 6;
        striker->addRuns(6);
    }
}

const std::vector<Player*>& Match::getBattingTeam() const {
    return batting_team;
}

const std::vector<Player*>& Match::getBowlingTeam() const {
    return bowling_team;
}

std::string Match::getBattingTeamName() const {
    return batting_team_name;
}

std::string Match::getBowlingTeamName() const {
    return bowling_team_name;
}

int Match::getCurrentOver() const {
    return current_over;
}

int Match::getCurrentBall() const {
    return current_ball;
}

int Match::getTotalRuns() const {
    return total_runs;
}

int Match::getWickets() const {
    return wickets;
}

void Match::cleanup() {
    for (auto player : india_team) {
        delete player;
    }
    for (auto player : england_team) {
        delete player;
    }
    india_team.clear();
    england_team.clear();
    batting_team.clear();
    bowling_team.clear();
}
