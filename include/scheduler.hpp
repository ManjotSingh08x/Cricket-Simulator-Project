#ifndef SCHEDULER_HPP
#define SCHEDULER_HPP

#include <string>
#include <vector>
#include <set>
using namespace std;
class Player;

enum class SchedulerMode{
    FCFS,
    SJF
};

struct BatsmanWaitRecord{
    string name;
    int position;
    int expected_balls;
    double avg;
    double wicket_prob_modifier;
    int arrival_ball;
    int bat_start_ball;
    int waiting_balls;
};

class BattingScheduler{
public:
    BattingScheduler(SchedulerMode mode);

    vector<Player*> schedule(const vector<Player*>& batting_team);

    void recordArrival(const string& name,int ball_number);

    void recordBatStart(const string& name,int ball_number);

    double computeAndLog(const string& filepath) const;

    static void saveComparisonLog(const string& filepath,
                                 const vector<BatsmanWaitRecord>& fcfs,
                                 const vector<BatsmanWaitRecord>& sjf);

    static void saveGanttChart(const string& filepath,
                              const vector<BatsmanWaitRecord>& fcfs,
                              const vector<BatsmanWaitRecord>& sjf);

    SchedulerMode getMode() const{
        return mode;
    }

    const vector<BatsmanWaitRecord>& getRecords() const{
        return records;
    }

private:
    SchedulerMode mode;
    vector<BatsmanWaitRecord> records;
    set<string> bat_started;
};

#endif