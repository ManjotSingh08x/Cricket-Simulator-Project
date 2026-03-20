#include "match.hpp"
#include "loader.hpp"
#include <iostream>
#include <cstdlib>
#include <random>

Match::Match() {}

Match::~Match() {
    cleanup();
}

void Match::cleanup() {
    pthread_mutex_destroy(&context.pitch_mutex);
    pthread_cond_destroy(&context.pitch_cv);
    pthread_mutex_destroy(&context.field_mutex);
    pthread_cond_destroy(&context.field_cv);
    pthread_cond_destroy(&context.umpire_cv);
    pthread_mutex_destroy(&context.roster_mutex);
    pthread_cond_destroy(&context.roster_cv);

    for (auto player : india_team) delete player;
    for (auto player : england_team) delete player;

    india_team.clear();
    england_team.clear();
    batting_team.clear();
    bowling_team.clear();
}

bool Match::start(const std::string& india_path, const std::string& england_path) {
    if (!TeamLoader::load(india_path, india_team) || !TeamLoader::load(england_path, england_team)) {
        return false;
    }
    return true;
}

bool Match::toss() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 1);

    if (dis(gen) == 0) {
        batting_team = india_team;
        bowling_team = england_team;
        batting_team_name = "India";
        bowling_team_name = "England";
    } else {
        batting_team = england_team;
        bowling_team = india_team;
        batting_team_name = "England";
        bowling_team_name = "India";
    }
    std::cout << "Toss won by " << bowling_team_name << ". They choose to bowl first." << std::endl;
    return true;
}

void Match::setBattingOrder(const std::vector<int>& new_indices) {
    if (new_indices.size() != batting_team.size()) return;
    std::vector<Player*> temp_team;
    temp_team.reserve(batting_team.size());
    for (int index : new_indices) temp_team.push_back(batting_team[index]);
    batting_team = temp_team;
}

void Match::setBowlingOrder(const std::vector<int>& new_indices) {
    if (new_indices.size() != bowling_team.size()) return;
    std::vector<Player*> temp_team;
    temp_team.reserve(bowling_team.size());
    for (int index : new_indices) temp_team.push_back(bowling_team[index]);
    bowling_team = temp_team;
}

bool Match::run(int num_overs) {
    target_overs = num_overs;
    total_runs = 0;
    wickets = 0;
    current_over = 0;
    current_ball = 0;

    context.match_active = true;
    context.ball_delivered = false;
    context.ball_in_air = false;

    striker = batting_team[0];
    non_striker = batting_team[1];
    pthread_mutex_lock(&context.roster_mutex);
    striker->setStriker(true);
    non_striker->setStriker(false);
    std::cout << "Opening batsmen: " << striker->getName() << " and " << non_striker->getName() << std::endl;

    pthread_cond_broadcast(&context.roster_cv);
    pthread_mutex_unlock(&context.roster_mutex);
    current_bowler = nullptr;

    int quarter_assign = 0;
    for (size_t i = 0; i < bowling_team.size(); ++i) {
        if (bowling_team[i]->getRole() == PlayerRole::BOWLER && current_bowler == nullptr) {
            current_bowler = dynamic_cast<Bowler*>(bowling_team[i]);
            bowling_team[i]->setCurrentlyBowling(true);
        } else {
            bowling_team[i]->setCurrentlyBowling(false);
            bowling_team[i]->setFieldingQuarter(quarter_assign % 4);
            quarter_assign++;
        }
    }
    std::cout << "Lead bowler: " << current_bowler->getName() << std::endl;

    for (auto player : batting_team) {
        player->setContext(&context);
        player->setIsFieldingTeam(false);
        player->startThread();
    }
    for (auto player : bowling_team) {
        player->setContext(&context);
        player->setIsFieldingTeam(true);
        player->startThread();
    }

    while (current_over < target_overs && wickets < 10) {
        for (int ball = 0; ball < 6 && wickets < 10; ++ball) {
            pthread_mutex_lock(&context.field_mutex);

            while (context.fielders_ready < 10 && context.match_active) {
                pthread_cond_wait(&context.umpire_cv, &context.field_mutex);
            }

            context.ball_dead = false;
            context.runs_scored_this_ball = 0;
            context.is_wicket_this_ball = false;
            pthread_mutex_unlock(&context.field_mutex);

            pthread_mutex_lock(&context.pitch_mutex);
            context.bowler_turn = true;
            pthread_cond_broadcast(&context.pitch_cv);
            pthread_mutex_unlock(&context.pitch_mutex);

            pthread_mutex_lock(&context.field_mutex);
            while (!context.ball_dead && context.match_active) {
                pthread_cond_wait(&context.umpire_cv, &context.field_mutex);
            }

            total_runs += context.runs_scored_this_ball;
            pthread_mutex_lock(&context.roster_mutex);
            if (context.is_wicket_this_ball) {
                wickets++;
                if (striker) {
                    striker->setOut(true);
                    striker->setStriker(false);
                }
                if (static_cast<size_t>(wickets + 1) < batting_team.size()) {
                    Player* next_p = batting_team[wickets + 1];
                    striker = next_p;
                    if (striker) striker->setStriker(true);
                } else {
                    striker = nullptr;
                }
            } else if (context.runs_scored_this_ball % 2 != 0) {
                if (striker && non_striker) {
                    striker->setStriker(false);
                    non_striker->setStriker(true);
                    std::swap(striker, non_striker);
                }
            }
            pthread_cond_broadcast(&context.roster_cv);
            pthread_mutex_unlock(&context.roster_mutex);

            context.ball_in_air = false;
            pthread_cond_broadcast(&context.umpire_cv);
            pthread_mutex_unlock(&context.field_mutex);

            current_ball++;
            std::cout << "Over " << current_over + 1 << "." << current_ball << " - Score: " << total_runs << "/" << wickets << std::endl;
        }

        current_over++;
        current_ball = 0;

        if (striker && non_striker) {
            pthread_mutex_lock(&context.roster_mutex);
            striker->setStriker(false);
            non_striker->setStriker(true);
            std::swap(striker, non_striker);
            pthread_cond_broadcast(&context.roster_cv);
            pthread_mutex_unlock(&context.roster_mutex);
        }

        int next_bowler_idx = -1;
        for (size_t i = 0; i < bowling_team.size(); ++i) {
            if (bowling_team[i] == current_bowler) {
                next_bowler_idx = (i + 1) % bowling_team.size();
                break;
            }
        }

        if (next_bowler_idx != -1) {
            for (size_t i = 0; i < bowling_team.size(); ++i) {
                int check_idx = (next_bowler_idx + i) % bowling_team.size();
                if (bowling_team[check_idx]->getRole() == PlayerRole::BOWLER) {
                    if (current_bowler) current_bowler->setCurrentlyBowling(false);
                    current_bowler = dynamic_cast<Bowler*>(bowling_team[check_idx]);
                    if (current_bowler) current_bowler->setCurrentlyBowling(true);
                    break;
                }
            }
        }
    }

    context.match_active = false;
    pthread_mutex_lock(&context.pitch_mutex);
    pthread_cond_broadcast(&context.pitch_cv);
    pthread_mutex_unlock(&context.pitch_mutex);

    pthread_mutex_lock(&context.field_mutex);
    pthread_cond_broadcast(&context.field_cv);
    pthread_cond_broadcast(&context.umpire_cv);
    pthread_mutex_unlock(&context.field_mutex);

    pthread_mutex_lock(&context.roster_mutex);
    pthread_cond_broadcast(&context.roster_cv);
    pthread_mutex_unlock(&context.roster_mutex);

    for (auto player : batting_team) player->joinThread();
    for (auto player : bowling_team) player->joinThread();

    return true;
}

const std::vector<Player*>& Match::getBattingTeam() const { return batting_team; }
const std::vector<Player*>& Match::getBowlingTeam() const { return bowling_team; }
std::string Match::getBattingTeamName() const { return batting_team_name; }
std::string Match::getBowlingTeamName() const { return bowling_team_name; }
int Match::getCurrentOver() const { return current_over; }
int Match::getCurrentBall() const { return current_ball; }
int Match::getTotalRuns() const { return total_runs; }
int Match::getWickets() const { return wickets; }