#include "scheduler.hpp"
#include "player.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>

using namespace std;

BattingScheduler::BattingScheduler(SchedulerMode m) : mode(m) {}

vector<Player*> BattingScheduler::schedule(const vector<Player*>& batting_team){
    vector<Player*> ordered = batting_team;
    records.clear();
    bat_started.clear();

    if(mode==SchedulerMode::SJF)
    {
        stable_sort(ordered.begin(),ordered.end(),
        [](const Player* a,const Player* b){
            return a->getExpectedBalls() < b->getExpectedBalls();
        });
    }

    for(int i=0;i<(int)ordered.size();i++)
    {
        int eb = ordered[i]->getExpectedBalls();
        double modifier = (eb>0)?(1.0/eb):1.0;
        ordered[i]->setWicketProbModifier(modifier);

        BatsmanWaitRecord rec;
        rec.name = ordered[i]->getName();
        rec.position = i+1;
        rec.expected_balls = eb;
        rec.avg = ordered[i]->getAvg();
        rec.wicket_prob_modifier = modifier;
        rec.arrival_ball = -1;
        rec.bat_start_ball = -1;
        rec.waiting_balls = 0;

        records.push_back(rec);
    }

    return ordered;
}

// store when player enters queue
void BattingScheduler::recordArrival(const string& name,int ball_number){
    for(int i=0;i<(int)records.size();i++)
    {
        if(records[i].name==name && records[i].arrival_ball<0)
        {
            records[i].arrival_ball = ball_number;
            return;
        }
    }
}

// store first time player bats
void BattingScheduler::recordBatStart(const string& name,int ball_number){
    if(bat_started.count(name)) return;

    for(int i=0;i<(int)records.size();i++)
    {
        if(records[i].name==name)
        {
            records[i].bat_start_ball = ball_number;
            bat_started.insert(name);
            return;
        }
    }
}

double BattingScheduler::computeAndLog(const string& filepath) const{
    ofstream out(filepath,ios::app);

    string mode_str = (mode==SchedulerMode::FCFS)?"FCFS":"SJF";

    out<<endl<<"------- "<<mode_str<<" Batting Scheduler -------"<<endl;
    out<<left
       <<setw(4)<<"Pos"
       <<setw(24)<<"Name"
       <<setw(10)<<"ExpBalls"
       <<setw(7)<<"Avg"
       <<setw(9)<<"Modifier"
       <<setw(10)<<"Arrived@"
       <<setw(10)<<"BatAt@"
       <<setw(8)<<"Wait"
       <<endl;

    double total_wait=0,middle_wait=0;
    int total_count=0,middle_count=0;

    for(int i=0;i<(int)records.size();i++)
    {
        bool did_bat = (records[i].bat_start_ball>=0);
        int wait = did_bat ? (records[i].bat_start_ball - records[i].arrival_ball) : 0;

        if(did_bat)
        {
            total_wait += wait;
            total_count++;

            if(records[i].position>=3 && records[i].position<=8)
            {
                middle_wait += wait;
                middle_count++;
            }
        }

        out<<left
           <<setw(4)<<records[i].position
           <<setw(24)<<records[i].name
           <<setw(10)<<records[i].expected_balls
           <<setw(7)<<fixed<<setprecision(1)<<records[i].avg
           <<setw(9)<<fixed<<setprecision(2)<<records[i].wicket_prob_modifier
           <<setw(10)<<records[i].arrival_ball
           <<setw(10)<<(did_bat?to_string(records[i].bat_start_ball):"DNB")
           <<setw(8)<<(did_bat?to_string(wait):"-")
           <<endl;
    }

    double avg_all = total_count>0 ? total_wait/total_count : 0.0;
    double avg_middle = middle_count>0 ? middle_wait/middle_count : 0.0;

    out<<"Average waiting time all "<<fixed<<setprecision(2)<<avg_all << " Balls "<<endl;
    out<<"Average waiting time middle "<<fixed<<setprecision(2)<<avg_middle<< " Balls "<<endl<<endl;

    return avg_middle;
}

// prints gantt chart
void BattingScheduler::saveGanttChart(const string& filepath,
                                      const vector<BatsmanWaitRecord>& fcfs,
                                      const vector<BatsmanWaitRecord>& sjf){

    ofstream out(filepath);

    auto write_chart = [&](const string& title,const vector<BatsmanWaitRecord>& recs){

        int max_ball=0;

        for(int i=0;i<(int)recs.size();i++)
        {
            if(recs[i].bat_start_ball>=0)
            {
                max_ball = max(max_ball, recs[i].bat_start_ball + recs[i].expected_balls);
            }
        }

        if(max_ball==0) max_ball=120;

        out<<title<<endl;

        for(int i=0;i<(int)recs.size();i++)
        {
            out<<recs[i].name<<" ";

            if(recs[i].bat_start_ball<0)
            {
                out<<"DNB";
            }
            else{
                out<<string(recs[i].bat_start_ball,'.');
                int bat_chars = max(1,recs[i].expected_balls);
                out<<string(bat_chars,'#');
            }

            out<<endl;
        }

        out<<endl;
    };

    write_chart("FCFS",fcfs);
    write_chart("SJF",sjf);
}

void BattingScheduler::saveComparisonLog(const string& filepath,
                                         const vector<BatsmanWaitRecord>& fcfs,
                                         const vector<BatsmanWaitRecord>& sjf){

    ofstream out(filepath,ios::app);

    map<string,pair<int,int>> fcfs_map;
    map<string,pair<int,int>> sjf_map;

    for(int i=0;i<(int)fcfs.size();i++)
    {
        if(fcfs[i].bat_start_ball>=0)
        {
            fcfs_map[fcfs[i].name] = {fcfs[i].position,
            max(0,fcfs[i].bat_start_ball - fcfs[i].arrival_ball)};
        }
    }

    for(int i=0;i<(int)sjf.size();i++)
    {
        if(sjf[i].bat_start_ball>=0)
        {
            sjf_map[sjf[i].name] = {sjf[i].position,
            max(0,sjf[i].bat_start_ball - sjf[i].arrival_ball)};
        }
    }

    double all_fcfs=0,all_sjf=0;
    int count=0;

    for(int i=0;i<(int)fcfs.size();i++)
    {
        if(fcfs[i].bat_start_ball<0) continue;

        int fw = max(0,fcfs[i].bat_start_ball - fcfs[i].arrival_ball);

        if(sjf_map.count(fcfs[i].name))
        {
            int sw = sjf_map[fcfs[i].name].second;
            all_fcfs += fw;
            all_sjf += sw;
            count++;
        }
    }

    if(count>0)
    {
        out<<"Avg FCFS "<<fixed<<setprecision(2)<<all_fcfs/count<<" Balls "<<endl;
        out<<"Avg SJF "<<fixed<<setprecision(2)<<all_sjf/count<< " Balls "<<endl;
    }

    out<<endl;
}