#include "player.hpp"
#include <iostream>
#include <random>
using namespace std;

Player::Player(const string& name, PlayerRole role, double strike_rate, 
    double avg, int expected_balls,int thread_priority,
    bool death_specialist,const PlayerStats& stats)
: name(name), role(role), strike_rate(strike_rate), avg(avg),
  expected_balls(expected_balls), thread_priority(thread_priority),
  death_specialist(death_specialist), stats(stats) {}

string Player::getName() const { return name;}
PlayerRole Player::getRole() const { return role; }
double Player::getStrikeRate() const {return strike_rate;}
double Player::getAvg() const { return avg;}
int Player::getExpectedBalls() const {return expected_balls;}
int Player::getThreadPriority() const {return thread_priority;}
bool Player::deathSpecialist() const { return death_specialist;}
bool Player::Out() const {return out;}
const PlayerStats& Player::getStats() const { return stats; }

void Player::setName(const string& name){ this->name = name;}
void Player::setPriority(int priority){ thread_priority = priority;}
void Player::setContext(MatchContext* ctx){context = ctx;}
void Player::setDeadlockState(DeadlockState* deadlock_state){ this -> deadlock_state = deadlock_state;}
void Player::setFieldingQuarter(int q){ fielding_quarter = q;}
void Player::setCurrentlyBowling(bool s){ currently_bowling = s;}
void Player::setStriker(bool s){ striker = s;}
void Player::setOut(bool o){ out = o;}
void Player::setFieldingTeam(bool s){ fielding_team = s;}
void Player::setWicketProbModifier(double m){ wicket_prob_modifier = m;}

void Player::addRuns(int r){ runs_scored += r;}
void Player::addBall(){ balls_faced++;}
int Player::getRunsScored() const {return runs_scored;}
int Player::getBallsFaced() const {return balls_faced;}

void Player::startThread(){
    pthread_create(&thread_id, nullptr, Player::threadEntry, this);
}
void Player::joinThread(){
    pthread_join(thread_id, nullptr);
}

void* Player::threadEntry(void* arg){
    Player* player = static_cast<Player*>(arg);

    if(player -> deadlock_state){
        const char* type;
        if(!player->fielding_team) type = "BATSMAN";
        else if(player->currently_bowling) type = "BOWLER";
        else type = "FIELDER";

        player -> deadlock_idx = player -> deadlock_state -> registerThread(player->name.c_str(),type);
    }
    player->threadLoop();
    return nullptr;
}

void Player :: deadlockReq(int res){
    if(deadlock_state && deadlock_idx>=0) deadlock_state->request[deadlock_idx][res] = 1;
}
void Player :: deadlockAcq(int res){
    if(deadlock_state && deadlock_idx >=0){
        deadlock_state -> max_alloc[deadlock_idx][res]=1;
        deadlock_state->request[deadlock_idx][res]=0;
    }
}
void Player::deadlockRel(int res){
    if(deadlock_state && deadlock_idx>=0) deadlock_state->max_alloc[deadlock_idx][res]=0;
}

BallData Player::calculateBowling(const PlayerStats& bowler_stats){
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<> dis(-5.0,5.0);
    std::uniform_real_distribution<> dis_prob(0.0,1.0);

    BallData ball;

    ball.speed = bowler_stats.pace_skill*150.0 + dis(gen);
    ball.swing = bowler_stats.swing_skill*10.0 + dis(gen)*(0.5);
    ball.spin  = bowler_stats.spin_skill*10.0  + dis(gen)*(0.5);

    double wide_prob = (1.0-bowler_stats.line_accuracy)*(0.30);
    ball.wide = (dis_prob(gen) < wide_prob);

    return ball;
}

BattingResult Player::calculateBatting(const BallData& incoming_ball,const PlayerStats& batter_stats){
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<> dis_quarter(0,3);
    std::uniform_real_distribution<> dis_prob(0.0,1.0);

    BattingResult res;
    res.hit_quarter = dis_quarter(gen);
    res.runs_scored=0;
    res.wicket=false;

    double ball_threat = (incoming_ball.speed/160.0)*0.40 + (incoming_ball.swing/10.0)*0.30 + (incoming_ball.spin/10.0)*0.30;
    ball_threat = std::max(0.0, min(1.0,ball_threat));
    double batter_skill = batter_stats.power_hitting*0.5 + batter_stats.shot_selection*.5;
    batter_skill = max(0.0,std::min(1.0,batter_skill));
    double advantage = batter_skill- ball_threat;
    double wicket_prob = wicket_prob_modifier * (1.0 + ball_threat*0.60 - batter_skill*0.40);
    wicket_prob = max(0.01, min(0.50,wicket_prob));
    res.wicket = (dis_prob(gen) < wicket_prob);
    double shift = advantage*0.20;
    double twos_prob = 0.14;
    double ones_prob=0.28;
    double dot_prob = max(0.10, min(0.65,0.38-shift));
    double threes_prob = 0.04;
    double fours_prob = max(0.04, min(0.25,0.10 + shift*0.75));
    double random_prob = dis_prob(gen);

    if(random_prob < dot_prob) res.runs_scored=0;
    else if (random_prob < dot_prob + ones_prob) res.runs_scored = 1;
    else if(random_prob < dot_prob + ones_prob + twos_prob) res.runs_scored = 2;
    else if(random_prob < dot_prob + ones_prob + threes_prob) res.runs_scored = 3;
    else if (random_prob < dot_prob + ones_prob + threes_prob + fours_prob) res.runs_scored = 4;
    else res.runs_scored = 6;

    if(res.wicket) res.runs_scored=0;

    res.hit_ball.speed = incoming_ball.speed*(batter_stats.power_hitting > 0? batter_stats.power_hitting : 1.0);
    res.hit_ball.swing = 0.0;
    res.hit_ball.spin = 0.0;

    cout<<"Is Wicket? "<<res.wicket<<" Runs: "<<res.runs_scored <<" Quarter: "<<res.hit_quarter<<endl;
    return res;
}

bool Player::calculateFielding(const BallData& hit_ball,const PlayerStats& fielder_stats,int hit_quarter,int fielding_quarter){
    if(hit_quarter!=fielding_quarter) return false;

    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<> dis(0.0,1.0);

    double speed_modifier = (hit_ball.speed > 130.0) ? 0.7 : 1.0;
    double catch_chance = fielder_stats.catching_efficiency * 0.001 * speed_modifier;
    return (catch_chance > 0.0 && dis(gen) < catch_chance);
}

void Player::fielderThreadLoop(){
    random_device rd;
    mt19937 gen(rd());

    while(context->match_active){
        deadlockReq(DeadlockState::RES_FIELD);
        pthread_mutex_lock(&context->field_mutex);
        deadlockAcq(DeadlockState::RES_FIELD);

        while(!context->ball_in_air && context->match_active){
            deadlockCondWaitEnter(DeadlockState::RES_FIELD);
            pthread_cond_wait(&context->field_cv,&context->field_mutex);
            deadlockCondWaitExit(DeadlockState::RES_FIELD);
        }

        if(!context->match_active){
            deadlockRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }

        if(!context->ball_dead && !context->wicket_this_ball){
            bool caught = calculateFielding(context->current_ball,stats,context->hit_quarter,fielding_quarter);
            if(caught){
                context->wicket_this_ball=true;
                context->caught_this_ball=true;
                context->ball_dead=true;
                context->runs_scored_this_ball=0;
            }
        }

        context->fielders_pending--;

        if(context->fielders_pending==0){
            context->ball_dead=true;
            pthread_cond_broadcast(&context->umpire_cv);
        }

        while(context->ball_in_air && context->match_active){
            deadlockCondWaitEnter(DeadlockState::RES_FIELD);
            pthread_cond_wait(&context->umpire_cv,&context->field_mutex);
            deadlockCondWaitExit(DeadlockState::RES_FIELD);
        }

        if(!context->match_active){
            deadlockRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }

        context->fielders_ready++;

        if(context->fielders_ready==10){
            pthread_cond_broadcast(&context->umpire_cv);
        }

        deadlockRel(DeadlockState::RES_FIELD);
        pthread_mutex_unlock(&context->field_mutex);
    }
}

void Player::batsmanThreadLoop(){
    while(context && context->match_active){
        deadlockReq(DeadlockState::RES_ROSTER);
        pthread_mutex_lock(&context->roster_mutex);
        deadlockAcq(DeadlockState::RES_ROSTER);

        while(!striker && context->match_active){
            deadlockCondWaitEnter(DeadlockState::RES_ROSTER);
            pthread_cond_wait(&context->roster_cv,&context->roster_mutex);
            deadlockCondWaitExit(DeadlockState::RES_ROSTER);
        }

        deadlockRel(DeadlockState::RES_ROSTER);
        pthread_mutex_unlock(&context->roster_mutex);

        if(!context->match_active) break;

        deadlockReq(DeadlockState::RES_PITCH);
        pthread_mutex_lock(&context->pitch_mutex);
        deadlockAcq(DeadlockState::RES_PITCH);

        while((!context->ball_delivered || !striker) && context->match_active){
            deadlockCondWaitEnter(DeadlockState::RES_PITCH);
            pthread_cond_wait(&context->pitch_cv,&context->pitch_mutex);
            deadlockCondWaitExit(DeadlockState::RES_PITCH);
        }

        if(!context->match_active){
            deadlockRel(DeadlockState::RES_PITCH);
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }

        context->ball_delivered=false;
        deadlockRel(DeadlockState::RES_PITCH);
        pthread_mutex_unlock(&context->pitch_mutex);

        deadlockReq(DeadlockState::RES_FIELD);
        pthread_mutex_lock(&context->field_mutex);
        deadlockAcq(DeadlockState::RES_FIELD);

        if(context->current_ball.wide){
            context->wicket_this_ball=false;
            context->runs_scored_this_ball=1;
            context->hit_quarter=-1;
            context->fielders_pending=10;
            context->fielders_ready=0;
            context->ball_dead=true;
            context->ball_in_air=true;
            pthread_cond_broadcast(&context->field_cv);
            deadlockRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            continue;
        }

        BattingResult b_result = calculateBatting(context->current_ball,stats);

        context->current_ball = b_result.hit_ball;
        context->hit_quarter = b_result.hit_quarter;
        context->wicket_this_ball = b_result.wicket;
        context->runs_scored_this_ball = b_result.runs_scored;

        context->fielders_pending=10;
        context->fielders_ready=0;
        context->ball_dead=b_result.wicket;
        context->ball_in_air=true;

        pthread_cond_broadcast(&context->field_cv);

        deadlockRel(DeadlockState::RES_FIELD);
        pthread_mutex_unlock(&context->field_mutex);
    }
}

Batsman::Batsman(const string& name,double strike_rate,double avg,
    int expected_balls,int thread_priority,bool death_specialist,const PlayerStats& stats)
    : Player(name,PlayerRole::BATSMAN,strike_rate,avg,expected_balls,thread_priority,death_specialist,stats){}

void Batsman::play(){}

void Batsman::threadLoop(){
    if(fielding_team) fielderThreadLoop();
    else batsmanThreadLoop();
}

Bowler::Bowler(const std::string& name,PlayerRole role,double strike_rate,double avg,
int expected_balls,double economy,int max_overs,
int thread_priority,bool death_specialist,const PlayerStats& stats)
: Player(name,role,strike_rate,avg,expected_balls,thread_priority,death_specialist,stats),
  economy(economy), max_overs(max_overs){}

double Bowler::getEconomy() const {return economy;}
int Bowler::getMaxOvers() const {return max_overs;}
int Bowler::getOversBowled() const {return overs_bowled;}
int Bowler::getRunsConceded() const {return runs_conceded;}
int Bowler::getWicketsTaken() const {return wickets_taken;}

void Bowler::addOverBowled(int runs_in_over){
    if(overs_bowled<max_overs){
        overs_bowled++;
        runs_conceded+=runs_in_over;
    }
}
void Bowler::addWicket(){ wickets_taken++; }

void Bowler::play(){}

void Bowler::threadLoop(){
    if(!fielding_team){ batsmanThreadLoop(); return; }
    if(!currently_bowling){ fielderThreadLoop(); return; }

    while(context && context->match_active){
        deadlockReq(DeadlockState::RES_PITCH);
        pthread_mutex_lock(&context->pitch_mutex);
        deadlockAcq(DeadlockState::RES_PITCH);

        while(!context->bowler_turn && context->match_active){
            deadlockCondWaitEnter(DeadlockState::RES_PITCH);
            pthread_cond_wait(&context->pitch_cv,&context->pitch_mutex);
            deadlockCondWaitExit(DeadlockState::RES_PITCH);
        }

        if(!context->match_active){
            deadlockRel(DeadlockState::RES_PITCH);
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }

        context->bowler_turn=false;
        context->current_ball = calculateBowling(stats);
        context->ball_delivered=true;

        pthread_cond_broadcast(&context->pitch_cv);

        deadlockRel(DeadlockState::RES_PITCH);
        pthread_mutex_unlock(&context->pitch_mutex);
    }
}
