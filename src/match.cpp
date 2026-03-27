#include "match.hpp"
#include "loader.hpp"
#include "umpire.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <cstdlib>
#include <map>
#include <random>
#include <set>

Match::Match() {}

Match::~Match() {
    cleanup();
}

void Match::simulateBall() {}

void Match::cleanup() {
    pthread_mutex_destroy(&context.pitch_mutex);
    pthread_cond_destroy(&context.pitch_cv);
    pthread_mutex_destroy(&context.field_mutex);
    pthread_cond_destroy(&context.field_cv);
    pthread_cond_destroy(&context.umpire_cv);
    pthread_mutex_destroy(&context.roster_mutex);
    pthread_cond_destroy(&context.roster_cv);

    for (auto player : india_team)   delete player;
    for (auto player : england_team) delete player;

    india_team.clear();
    england_team.clear();
    batting_team.clear();
    bowling_team.clear();
}

void Match::maybeRecordBatStart(Player* p) {
    if (!p || !scheduler) return;
    const std::string& nm = p->getName();
    if (!batted_set.count(nm)) {
        scheduler->recordBatStart(nm, total_balls);
        batted_set.insert(nm);
    }
}

bool Match::start(const std::string& india_path, const std::string& england_path) {
    if (!TeamLoader::load(india_path, india_team) ||
        !TeamLoader::load(england_path, england_team)) {
        return false;
    }
    return true;
}

bool Match::toss(const std::string& force_batting_team) {
    if (!force_batting_team.empty()) {
        if (force_batting_team == "India") {
            batting_team = india_team;   bowling_team = england_team;
            batting_team_name = "India"; bowling_team_name = "England";
        } else {
            batting_team = england_team; bowling_team = india_team;
            batting_team_name = "England"; bowling_team_name = "India";
        }
    } else {
        std::mt19937 gen(std::random_device{}());
        std::uniform_int_distribution<> dis(0, 1);
        if (dis(gen) == 0) {
            batting_team = india_team;   bowling_team = england_team;
            batting_team_name = "India"; bowling_team_name = "England";
        } else {
            batting_team = england_team; bowling_team = india_team;
            batting_team_name = "England"; bowling_team_name = "India";
        }
    }
    std::cout << "Match Setup: Bowling Team is " << bowling_team_name
              << ", Batting Team is " << batting_team_name << "\n";
    return true;
}

void Match::setTargetRuns(int target) {
    target_runs = target;
}

void Match::setDeadlockEnabled(bool enabled) {
    deadlock_enabled_ = enabled;
}

bool Match::run(int num_overs, SchedulerMode mode) {
    target_overs = num_overs;
    total_runs   = 0;
    wickets      = 0;
    current_over = 0;
    current_ball = 0;
    total_balls  = 0;
    match_intensity = MatchIntensity::NORMAL;
    batted_set.clear();
    pitch_events.clear();

    // 1. Match Initialization & Thread Spawning: Sets up scheduler, roles, and deadlock detection.
    scheduler = std::make_unique<BattingScheduler>(mode);
    batting_team = scheduler->schedule(batting_team);

    for (auto player : batting_team)
        scheduler->recordArrival(player->getName(), 0);

    std::ofstream ball_log("logs/ball_by_ball.txt", std::ios::app);
    const std::string mode_str = (mode == SchedulerMode::FCFS) ? "FCFS" : "SJF";
    ball_log << "\nInnings Log: " << mode_str << " | " << batting_team_name << " Batting\n\n";

    context.match_active  = true;
    context.ball_delivered = false;
    context.ball_in_air   = false;

    striker     = batting_team[0];
    non_striker = batting_team[1];

    pthread_mutex_lock(&context.roster_mutex);
    striker->setStriker(true);
    non_striker->setStriker(false);
    std::cout << "Umpire: Striker set to " << striker->getName() << ", Non-striker set to " << non_striker->getName() << "\n";
    pthread_cond_broadcast(&context.roster_cv);
    pthread_mutex_unlock(&context.roster_mutex);

    maybeRecordBatStart(striker);

    auto isBowler = [](Player* p) {
        return p->getRole() == PlayerRole::BOWLER ||
               p->getRole() == PlayerRole::ALL_ROUNDER;
    };

    current_bowler = nullptr;
    int quarter_assign = 0;
    for (size_t i = 0; i < bowling_team.size(); ++i) {
        if (isBowler(bowling_team[i]) && current_bowler == nullptr) {
            current_bowler = dynamic_cast<Bowler*>(bowling_team[i]);
            bowling_team[i]->setCurrentlyBowling(true);
        } else {
            bowling_team[i]->setCurrentlyBowling(false);
            bowling_team[i]->setFieldingQuarter(quarter_assign % 4);
            quarter_assign++;
        }
    }
    std::cout << "Umpire: Opening bowler is " << current_bowler->getName() << "\n";

    DeadlockDetector detector(&context, 10);
    if (deadlock_enabled_) {
        detector.start();
    }

    for (auto player : batting_team) {
        player->setContext(&context);
        if (deadlock_enabled_) player->setDeadlockState(&context.dd);
        player->setIsFieldingTeam(false);
        player->startThread();
    }
    for (auto player : bowling_team) {
        player->setContext(&context);
        if (deadlock_enabled_) player->setDeadlockState(&context.dd);
        player->setIsFieldingTeam(true);
        player->startThread();
    }
    std::cout << "System: Player threads initialized and running.\n";

    while (current_over < target_overs && wickets < 10 &&
           (target_runs < 0 || total_runs < target_runs)) {
        int legal_balls = 0;   
        int over_start_runs = total_runs;   
        
        // 2. Ball Resolution & Roster Management: Processes runs, wickets, and strike rotation.
        while (legal_balls < 6 && wickets < 10 &&
               (target_runs < 0 || total_runs < target_runs)) {
            bool is_wide_ball = false;
            std::cout << "\nUmpire: Commencing Over " << current_over << ", Ball " << legal_balls + 1 << ".\n";

            pthread_mutex_lock(&context.field_mutex);
            while (context.fielders_ready < 10 && context.match_active)
                pthread_cond_wait(&context.umpire_cv, &context.field_mutex);

            context.ball_dead             = false;
            context.runs_scored_this_ball = 0;
            context.is_wicket_this_ball   = false;
            context.is_caught_this_ball   = false;
            pthread_mutex_unlock(&context.field_mutex);

            pthread_mutex_lock(&context.pitch_mutex);
            context.bowler_turn = true;
            pthread_cond_broadcast(&context.pitch_cv);
            pthread_mutex_unlock(&context.pitch_mutex);

            pthread_mutex_lock(&context.field_mutex);
            while (!context.ball_dead && context.match_active)
                pthread_cond_wait(&context.umpire_cv, &context.field_mutex);

            is_wide_ball = context.current_ball.is_wide;

            std::string batsman_this_ball = striker ? striker->getName() : "?";
            Player* ball_striker = striker;

            total_runs += context.runs_scored_this_ball;

            std::string outcome_str;
            pthread_mutex_lock(&context.roster_mutex);

            if (!is_wide_ball && ball_striker) {
                ball_striker->addBall();
                ball_striker->addRuns(context.runs_scored_this_ball);
            }

            if (context.is_wicket_this_ball) {
                wickets++;
                outcome_str = "WICKET";
                if (striker) {
                    striker->setOut(true);
                    striker->setStriker(false);
                }
                if (static_cast<size_t>(wickets + 1) < batting_team.size()) {
                    Player* next_p = batting_team[wickets + 1];
                    striker = next_p;
                    striker->setStriker(true);
                    maybeRecordBatStart(striker);
                } else {
                    striker = nullptr;
                }
                maybeRecordBatStart(non_striker);
            } else if (is_wide_ball) {
                outcome_str = "WIDE +1";
            } else if (context.runs_scored_this_ball % 2 != 0) {
                outcome_str = std::to_string(context.runs_scored_this_ball) + " run(s) [swap]";
                if (striker && non_striker) {
                    striker->setStriker(false);
                    non_striker->setStriker(true);
                    std::swap(striker, non_striker);
                    maybeRecordBatStart(striker);
                }
            } else {
                outcome_str = std::to_string(context.runs_scored_this_ball) + " run(s)";
            }
            pthread_cond_broadcast(&context.roster_cv);
            pthread_mutex_unlock(&context.roster_mutex);

            {
                PitchBallEvent ev;
                ev.total_ball  = total_balls;
                ev.over        = current_over;
                ev.ball_in_over = is_wide_ball ? 0 : (legal_balls + 1);
                ev.bowler      = current_bowler ? current_bowler->getName() : "?";
                ev.batsman     = batsman_this_ball;
                ev.is_wide     = is_wide_ball;
                ev.runs        = context.runs_scored_this_ball;
                ev.is_wicket   = context.is_wicket_this_ball;
                ev.is_caught   = context.is_caught_this_ball;
                pitch_events.push_back(ev);
            }

            if (ball_log.is_open()) {
                ball_log << "Over " << current_over + 1
                         << "." << (is_wide_ball ? std::string("W") : std::to_string(legal_balls + 1))
                         << " | " << (current_bowler ? current_bowler->getName() : "?")
                         << " -> " << batsman_this_ball
                         << " | " << outcome_str
                         << " | Score: " << total_runs << "/" << wickets
                         << "\n";
            }

            context.ball_in_air = false;
            pthread_cond_broadcast(&context.umpire_cv);
            pthread_mutex_unlock(&context.field_mutex);

            if (!is_wide_ball) {
                legal_balls++;
                current_ball++;
            }
            total_balls++;

            std::cout << "Umpire: Score Update - " << total_runs << "/" << wickets << (is_wide_ball ? " (WIDE)" : "") << "\n";
        }

        current_over++;
        current_ball = 0;

        std::cout << "Umpire: Over " << current_over << " complete. Rotating strike and assigning new bowler.\n";

        if (striker && non_striker) {
            pthread_mutex_lock(&context.roster_mutex);
            striker->setStriker(false);
            non_striker->setStriker(true);
            std::swap(striker, non_striker);
            maybeRecordBatStart(striker);
            pthread_cond_broadcast(&context.roster_cv);
            pthread_mutex_unlock(&context.roster_mutex);

            pthread_mutex_lock(&context.pitch_mutex);
            pthread_cond_broadcast(&context.pitch_cv);
            pthread_mutex_unlock(&context.pitch_mutex);

            std::cout << "Umpire: End-of-over strike swap completed.\n";
        }

        if (current_bowler)
            current_bowler->addOverBowled(total_runs - over_start_runs);

        // 3. Phase Evaluation & Bowler Rotation: Manages death overs and strict consecutive bowler constraints.
        match_intensity = (current_over >= target_overs - DEATH_OVERS_THRESHOLD)
                          ? MatchIntensity::HIGH
                          : MatchIntensity::NORMAL;

        if (match_intensity == MatchIntensity::HIGH)
            std::cout << "Umpire: Death overs threshold reached. Match intensity is HIGH.\n";

        Bowler* outgoing_bowler = current_bowler;
        int next_bowler_idx = -1;
        for (size_t i = 0; i < bowling_team.size(); ++i) {
            if (bowling_team[i] == current_bowler) {
                next_bowler_idx = static_cast<int>((i + 1) % bowling_team.size());
                break;
            }
        }
        
        if (next_bowler_idx != -1) {
            bool rotated = false;
            for (size_t i = 0; i < bowling_team.size(); ++i) {
                size_t idx = (static_cast<size_t>(next_bowler_idx) + i) % bowling_team.size();
                Player* candidate = bowling_team[idx];
                if (!isBowler(candidate)) continue;
                Bowler* b = dynamic_cast<Bowler*>(candidate);
                if (!b) continue;
                if (b == outgoing_bowler) continue;
                int remaining = b->getMaxOvers() - b->getOversBowled();
                if (remaining <= 0) continue;

                if (match_intensity == MatchIntensity::HIGH) {
                    if (!candidate->isDeathSpecialist()) continue;
                } else {
                    if (candidate->isDeathSpecialist() && remaining < DEATH_OVERS_THRESHOLD) continue;
                }

                if (current_bowler) current_bowler->setCurrentlyBowling(false);
                current_bowler = b;
                current_bowler->setCurrentlyBowling(true);
                rotated = true;
                break;
            }
            
            if (!rotated) {
                for (size_t i = 0; i < bowling_team.size(); ++i) {
                    size_t idx = (static_cast<size_t>(next_bowler_idx) + i) % bowling_team.size();
                    Player* candidate = bowling_team[idx];
                    if (!isBowler(candidate)) continue;
                    Bowler* b = dynamic_cast<Bowler*>(candidate);
                    if (!b) continue;
                    if (b == outgoing_bowler) continue;
                    int remaining = b->getMaxOvers() - b->getOversBowled();
                    if (remaining <= 0) continue;
                    if (current_bowler) current_bowler->setCurrentlyBowling(false);
                    current_bowler = b;
                    current_bowler->setCurrentlyBowling(true);
                    rotated = true;
                    break;
                }
            }
            
            if (!rotated) {
                std::cout << "Umpire: Warning - No other eligible bowler available. "
                          << (outgoing_bowler ? outgoing_bowler->getName() : "?")
                          << " must bowl consecutive overs.\n";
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

    if (deadlock_enabled_) {
        context.dd.active = false;
        detector.join();
    }

    scheduler->computeAndLog("logs/waiting_times.txt");

    if (ball_log.is_open()) {
        ball_log << "End of " << mode_str << " innings. "
                 << batting_team_name << " scored " << total_runs
                 << "/" << wickets << " in " << current_over << " over(s).\n";
    }

    savePitchGanttChart("logs/pitch_gantt.txt", mode);

    std::cout << "\nMatch Engine: Innings concluded. " << batting_team_name << " scored "
              << total_runs << "/" << wickets
              << " in " << current_over << " over(s) ["
              << mode_str << " scheduling].\n";

    return true;
}

// 4. Gantt Chart Generation: Maps sequential pitch acquisitions for visual timeline analysis.
void Match::savePitchGanttChart(const std::string& filepath, SchedulerMode mode) const {
    std::ofstream out(filepath, std::ios::app);
    if (!out.is_open()) return;

    const std::string mode_str = (mode == SchedulerMode::FCFS) ? "FCFS" : "SJF";
    out << "\nPitch-Resource Gantt Chart: " << mode_str << " | " << batting_team_name << " Batting\n"
        << "Legend (each delivery = 2 columns, left=bowler acquires, right=batsman acquires):\n"
        << "  'B' = bowler holds pitch_mutex - legal delivery\n"
        << "  'W' = bowler holds pitch_mutex - wide delivery\n"
        << "  '#' = batsman holds pitch_mutex - plays shot\n"
        << "  'X' = batsman holds pitch_mutex - plays and is OUT (bowled/LBW/other)\n"
        << "  'C' = batsman holds pitch_mutex - plays and is OUT (caught)\n"
        << "  'w' = batsman holds pitch_mutex - acknowledges wide (no shot)\n"
        << "  '.' = not holding\n"
        << "  '|' = over boundary (ruler row 1)  '1'-'9','A'-'K' = over number (ruler row 2)\n\n";

    std::vector<std::string> all_names;
    std::set<std::string>    seen;
    for (const auto& ev : pitch_events) {
        if (!seen.count(ev.bowler))  { all_names.push_back(ev.bowler);  seen.insert(ev.bowler);  }
        if (!seen.count(ev.batsman)) { all_names.push_back(ev.batsman); seen.insert(ev.batsman); }
    }

    int name_w = 18;
    for (const auto& n : all_names)
        name_w = std::max(name_w, static_cast<int>(n.size()) + 2);

    enum SlotPhase { BOWLER_PHASE, BATSMAN_PHASE };
    struct Slot {
        const PitchBallEvent* ev;
        SlotPhase phase;
    };
    std::vector<Slot> slots;
    slots.reserve(pitch_events.size() * 2);
    for (const auto& ev : pitch_events) {
        slots.push_back({&ev, BOWLER_PHASE});
        slots.push_back({&ev, BATSMAN_PHASE});
    }

    out << std::left << std::setw(name_w) << "Over#";
    int prev_over = -1;
    for (const auto& sl : slots) {
        if (sl.phase == BOWLER_PHASE && sl.ev->over != prev_over) {
            out << '|';
            prev_over = sl.ev->over;
        } else {
            out << ' ';
        }
    }
    out << "\n";

    out << std::left << std::setw(name_w) << "";
    prev_over = -1;
    for (const auto& sl : slots) {
        if (sl.phase == BOWLER_PHASE && sl.ev->over != prev_over) {
            int over_1idx = sl.ev->over + 1;
            char disp = (over_1idx <= 9)
                        ? static_cast<char>('0' + over_1idx)
                        : static_cast<char>('A' + (over_1idx - 10));
            out << disp;
            prev_over = sl.ev->over;
        } else {
            out << ' ';
        }
    }
    out << "\n";

    for (const auto& nm : all_names) {
        out << std::left << std::setw(name_w) << nm;
        for (const auto& sl : slots) {
            char cell = '.';
            if (sl.phase == BOWLER_PHASE) {
                if (sl.ev->bowler == nm)
                    cell = sl.ev->is_wide ? 'W' : 'B';
            } else {
                if (sl.ev->batsman == nm) {
                    if (sl.ev->is_wide)
                        cell = 'w';
                    else if (sl.ev->is_caught)
                        cell = 'C';
                    else if (sl.ev->is_wicket)
                        cell = 'X';
                    else
                        cell = '#';
                }
            }
            out << cell;
        }
        out << "\n";
    }
    out << "\n";
}

void Match::setBattingOrder(const std::vector<int>& new_indices) {
    if (new_indices.size() != batting_team.size()) return;
    std::vector<Player*> temp;
    temp.reserve(batting_team.size());
    for (int idx : new_indices) temp.push_back(batting_team[idx]);
    batting_team = temp;
}

void Match::setBowlingOrder(const std::vector<int>& new_indices) {
    if (new_indices.size() != bowling_team.size()) return;
    std::vector<Player*> temp;
    temp.reserve(bowling_team.size());
    for (int idx : new_indices) temp.push_back(bowling_team[idx]);
    bowling_team = temp;
}

const std::vector<Player*>& Match::getBattingTeam()  const { return batting_team; }
const std::vector<Player*>& Match::getBowlingTeam()  const { return bowling_team; }
std::string Match::getBattingTeamName() const { return batting_team_name; }
std::string Match::getBowlingTeamName() const { return bowling_team_name; }
int Match::getCurrentOver() const { return current_over; }
int Match::getCurrentBall() const { return current_ball; }
int Match::getTotalRuns()   const { return total_runs; }
int Match::getWickets()     const { return wickets; }