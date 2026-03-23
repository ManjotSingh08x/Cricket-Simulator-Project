#include "loader.hpp"
#include "match.hpp"
#include "scheduler.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace std;

int main() {
    try {
        constexpr int NUM_OVERS = 20;

        std::filesystem::create_directories("logs");

        {
            std::ofstream wt("logs/waiting_times.txt");
            wt << "Cricket Simulator - Batting Scheduler Comparison\n"
               
               << "(Time unit: balls faced  |  Middle order = positions 3-8)\n\n";
        }
        {
            std::ofstream bl("logs/ball_by_ball.txt");
            bl << "Cricket Simulator - Ball-by-Ball Log\n"
               << "\n";
        }
        {
            std::ofstream gc("logs/gantt_chart.txt");
            gc << ""; 
        }
        {
            std::ofstream pg("logs/pitch_gantt.txt");
            pg << "Cricket Simulator - Pitch-Resource Gantt Chart\n"
           
               << "Shows which thread (bowler 'B' / batsman '#') held pitch_mutex\n"
               << "for each delivery. 'W' = wide  'X' = batsman dismissed  '.' = idle.\n\n";
        }


        cout << "\nSystem: Initializing Match 1 (FCFS Scheduling).\n";
        Match fcfs_match;
        if (!fcfs_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Team data load failure.\n";
            return 1;
        }
        if (!fcfs_match.toss()) {
            cerr << "System Error: Toss execution failure.\n";
            return 1;
        }
        string batting_team = fcfs_match.getBattingTeamName();

        cout << "System: Executing FCFS match.\n";
        if (!fcfs_match.run(NUM_OVERS, SchedulerMode::FCFS)) {
            cerr << "System Error: FCFS match execution failure.\n";
            return 1;
        }
        cout << "System: FCFS match execution complete.\n";
        cout << "\nSystem: Initializing Match 2 (SJF Scheduling).\n";
        Match sjf_match;
        if (!sjf_match.start("stats/india.txt", "stats/england.txt")) {
            cerr << "System Error: Team data load failure.\n";
            return 1;
        }
        if (!sjf_match.toss(batting_team)) {
            cerr << "System Error: Toss execution failure.\n";
            return 1;
        }

        cout << "System: Executing SJF match.\n";
        if (!sjf_match.run(NUM_OVERS, SchedulerMode::SJF)) {
            cerr << "System Error: SJF match execution failure.\n";
            return 1;
        }
        cout << "System: SJF match execution complete.\n";

        // 4. Generate comparative scheduler analytics and output files
        if (fcfs_match.getScheduler() && sjf_match.getScheduler()) {
            BattingScheduler::saveComparisonLog(
                "logs/waiting_times.txt",
                fcfs_match.getScheduler()->getRecords(),
                sjf_match.getScheduler()->getRecords()
            );
            BattingScheduler::saveGanttChart(
                "logs/gantt_chart.txt",
                fcfs_match.getScheduler()->getRecords(),
                sjf_match.getScheduler()->getRecords()
            );
        }

        cout << "\nSystem: Simulation sequence complete.\n"
             << "System: Waiting-time analysis written to logs/waiting_times.txt\n"
             << "System: Ball-by-ball log written to logs/ball_by_ball.txt\n"
             << "System: Batting schedule Gantt written to logs/gantt_chart.txt\n"
             << "System: Pitch-resource Gantt written to logs/pitch_gantt.txt\n";

    } catch (const exception& e) {
        cerr << "System Fatal Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}