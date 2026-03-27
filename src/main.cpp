#include "loader.hpp"
#include "match.hpp"
#include "scheduler.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>

using namespace std;

static bool askDeadlockChoice() {
    cout << "\nSystem: Deadlock detection simulation initialization.\n"
         << "System: Enable OS-style deadlock detection? (yes/no): ";

    string input;
    while (true) {
        if (!(cin >> input)) {
            cout << "\n";
            return false;
        }
        transform(input.begin(), input.end(), input.begin(), ::tolower);
        if (input == "yes" || input == "y") return true;
        if (input == "no"  || input == "n") return false;
        cout << "System: Invalid input. Please type 'yes' or 'no': ";
    }
}

int main() {
    try {
        constexpr int NUM_OVERS = 20;

        const bool runDeadlock = askDeadlockChoice();
        if (runDeadlock)
            cout << "System: Deadlock detection ENABLED. Results will route to logs/deadlock_log.txt.\n";
        else
            cout << "System: Deadlock detection DISABLED. Running simulation without detector.\n";

        // 1. Log System Initialization: Ensure output directories and log file headers are ready
        std::filesystem::create_directories("logs");

        {
            std::ofstream wt("logs/waiting_times.txt");
            wt << "Cricket Simulator: Batting Scheduler Comparison\n"
               << "(Time unit: balls faced | Middle order = positions 3-8)\n\n";
        }
        {
            std::ofstream bl("logs/ball_by_ball.txt");
            bl << "Cricket Simulator: Ball-by-Ball Log\n\n";
        }
        {
            std::ofstream pg("logs/pitch_gantt.txt");
            pg << "Cricket Simulator: Pitch-Resource Gantt Chart\n"
               << "Shows which thread (bowler 'B' / batsman '#') held pitch_mutex for each delivery.\n"
               << "'W' = wide, 'X' = batsman dismissed, '.' = idle.\n\n";
        }
        {
            std::ofstream dl("logs/deadlock_log.txt");
            dl << "Cricket Simulator: Deadlock Detection Log\n";
            if (runDeadlock) {
                dl << "Algorithm: Standard OS deadlock detection\n"
                   << "Resources: pitch_mutex, field_mutex, roster_mutex (1 instance each)\n"
                   << "Check interval: ~10 ms (calibrated for ~10-15 checks per innings)\n"
                   << "Matrices: Allocation[i][j], Request[i][j], Available[j]\n\n";
            } else {
                dl << "Deadlock detection was DISABLED for this run.\n";
            }
        }

        // 2. Set 1: FCFS vs SJF Scheduler Benchmarking (Controlled Variable: Same Batting Team)
        cout << "\nSystem: Commencing Set 1 - Match 1 (FCFS Scheduling)\n";
        Match fcfs_match;
        if (!fcfs_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Failed to load team data.\n";
            return 1;
        }
        if (!fcfs_match.toss()) {
            cerr << "System Error: Failed to conduct toss.\n";
            return 1;
        }
        string batting_team = fcfs_match.getBattingTeamName();

        fcfs_match.setDeadlockEnabled(runDeadlock);
        if (!fcfs_match.run(NUM_OVERS, SchedulerMode::FCFS)) {
            cerr << "System Error: FCFS match failed.\n";
            return 1;
        }
        cout << "System: FCFS benchmark complete.\n";

        cout << "\nSystem: Commencing Set 1 - Match 2 (SJF Scheduling)\n";
        Match sjf_match;
        if (!sjf_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Failed to load team data.\n";
            return 1;
        }
        if (!sjf_match.toss(batting_team)) {
            cerr << "System Error: Failed to conduct toss.\n";
            return 1;
        }

        sjf_match.setDeadlockEnabled(runDeadlock);
        if (!sjf_match.run(NUM_OVERS, SchedulerMode::SJF)) {
            cerr << "System Error: SJF match failed.\n";
            return 1;
        }
        cout << "System: SJF benchmark complete.\n";

        if (fcfs_match.getScheduler() && sjf_match.getScheduler()) {
            BattingScheduler::saveComparisonLog(
                "logs/waiting_times.txt",
                fcfs_match.getScheduler()->getRecords(),
                sjf_match.getScheduler()->getRecords()
            );
        }

        cout << "\nSystem: Set 1 Metrics\n"
             << "FCFS score: " << fcfs_match.getTotalRuns() << "/" << fcfs_match.getWickets() << "\n"
             << "SJF score: " << sjf_match.getTotalRuns() << "/" << sjf_match.getWickets() << "\n"
             << "Logs generated in /logs directory.\n";

        // 3. Set 2: Full Two-Inning Match Simulation (SJF Scheduling for both innings)
        cout << "\nSystem: Commencing Set 2 - Innings 1 (SJF Scheduling)\n";
        Match inn1_match;
        if (!inn1_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Failed to load teams for innings 1.\n";
            return 1;
        }
        if (!inn1_match.toss(batting_team)) {
            cerr << "System Error: Failed to set teams for innings 1.\n";
            return 1;
        }
        
        inn1_match.setDeadlockEnabled(runDeadlock);
        if (!inn1_match.run(NUM_OVERS, SchedulerMode::SJF)) {
            cerr << "System Error: Innings 1 failed.\n";
            return 1;
        }
        cout << "System: Innings 1 complete.\n";

        int inn1_runs    = inn1_match.getTotalRuns();
        int inn1_wickets = inn1_match.getWickets();
        string inn1_bat  = inn1_match.getBattingTeamName();
        string inn1_bowl = inn1_match.getBowlingTeamName();
        int target       = inn1_runs + 1;

        cout << "System: " << inn1_bat << " posted " << inn1_runs << "/" << inn1_wickets << ". Target set to " << target << ".\n";

        cout << "\nSystem: Commencing Set 2 - Innings 2 Chase (SJF Scheduling)\n";
        Match inn2_match;
        if (!inn2_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Failed to load teams for innings 2.\n";
            return 1;
        }
        if (!inn2_match.toss(inn1_bowl)) {
            cerr << "System Error: Failed to set teams for innings 2.\n";
            return 1;
        }
        inn2_match.setTargetRuns(target);
        
        inn2_match.setDeadlockEnabled(runDeadlock);
        if (!inn2_match.run(NUM_OVERS, SchedulerMode::SJF)) {
            cerr << "System Error: Innings 2 failed.\n";
            return 1;
        }
        cout << "System: Innings 2 complete.\n";

        int inn2_runs    = inn2_match.getTotalRuns();
        int inn2_wickets = inn2_match.getWickets();
        string inn2_bat  = inn2_match.getBattingTeamName();

        // 4. Match Resolution: Determine the winner and generate final comprehensive logs
        string result;
        if (inn2_runs >= target) {
            int wkts_remaining = 10 - inn2_wickets;
            result = inn2_bat + " wins by " + to_string(wkts_remaining) + " wicket(s).";
        } else {
            int runs_margin = inn1_runs - inn2_runs;
            result = inn1_bat + " wins by " + to_string(runs_margin) + " run(s).";
        }

        {
            std::ofstream res("logs/match_result.txt");
            res << "Cricket Simulator: Full Match Result (Set 2)\n\n"
                << "Innings 1: " << inn1_bat << " scored " << inn1_runs << "/" << inn1_wickets << " (SJF)\n"
                << "Target: " << target << " runs\n\n"
                << "Innings 2: " << inn2_bat << " scored " << inn2_runs << "/" << inn2_wickets << " (SJF)\n\n"
                << "Result: " << result << "\n";
        }

        cout << "\nSystem: Match Resolution\n"
             << inn1_bat << ": " << inn1_runs << "/" << inn1_wickets << "\n"
             << inn2_bat << ": " << inn2_runs << "/" << inn2_wickets << " (Target: " << target << ")\n"
             << "Final Output: " << result << "\n"
             << "System: Simulation operations terminated successfully. Check /logs for details.\n";

    } catch (const exception& e) {
        cerr << "System Fatal Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}