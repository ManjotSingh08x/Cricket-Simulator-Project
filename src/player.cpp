#include "player.hpp"
#include "match_context.hpp"
#include <iostream>
#include <random>

Player::Player(const std::string& name, PlayerRole role, double strike_rate, double avg,
               int expected_balls, int thread_priority, bool is_death_specialist, const PlayerStats& stats)
    : name(name), role(role), strike_rate(strike_rate), avg(avg),
      expected_balls(expected_balls), thread_priority(thread_priority),
      is_death_specialist(is_death_specialist), stats(stats) {}

std::string Player::getName() const { return name; }
PlayerRole Player::getRole() const { return role; }
double Player::getStrikeRate() const { return strike_rate; }
double Player::getAvg() const { return avg; }
int Player::getExpectedBalls() const { return expected_balls; }
int Player::getThreadPriority() const { return thread_priority; }
bool Player::isDeathSpecialist() const { return is_death_specialist; }
bool Player::isOut() const { return is_out; }
const PlayerStats& Player::getStats() const { return stats; }

void Player::setName(const std::string& name) { this->name = name; }
void Player::setPriority(int priority) { this->thread_priority = priority; }
void Player::setContext(MatchContext* ctx) { context = ctx; }
void Player::setDeadlockState(DeadlockState* dd) { dd_state_ = dd; }
void Player::setFieldingQuarter(int quarter) { fielding_quarter = quarter; }
void Player::setCurrentlyBowling(bool status) { is_currently_bowling = status; }
void Player::setStriker(bool status) { is_striker = status; }
void Player::setOut(bool out) { is_out = out; }
void Player::setIsFieldingTeam(bool status) {is_fielding_team = status;}
void Player::setWicketProbModifier(double modifier) { wicket_prob_modifier = modifier; }

void Player::addRuns(int runs) { runs_scored += runs; }
void Player::addBall()         { balls_faced++; }
int  Player::getRunsScored() const { return runs_scored; }
int  Player::getBallsFaced()  const { return balls_faced; }

void Player::startThread() {
    pthread_create(&thread_id, nullptr, Player::threadEntry, this);
}

void Player::joinThread() {
    pthread_join(thread_id, nullptr);
}

void* Player::threadEntry(void* arg) {
    Player* player = static_cast<Player*>(arg);
    if (player->dd_state_) {
        const char* type;
        if (!player->is_fielding_team)            type = "BATSMAN";
        else if (player->is_currently_bowling)    type = "BOWLER";
        else                                      type = "FIELDER";
        player->dd_idx_ = player->dd_state_->registerThread(
            player->name.c_str(), type);
    }
    player->threadLoop();
    return nullptr;
}

void Player::ddReq(int res) {
    if (dd_state_ && dd_idx_ >= 0)
        dd_state_->request[dd_idx_][res] = 1;
}
void Player::ddAcq(int res) {
    if (dd_state_ && dd_idx_ >= 0) {
        dd_state_->alloc  [dd_idx_][res] = 1;
        dd_state_->request[dd_idx_][res] = 0;
    }
}
void Player::ddRel(int res) {
    if (dd_state_ && dd_idx_ >= 0)
        dd_state_->alloc[dd_idx_][res] = 0;
}

BallData Player::calculateBowling(const PlayerStats& bowler_stats) {
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<> dis(-5.0, 5.0);
    std::uniform_real_distribution<> dis_prob(0.0, 1.0);

    BallData ball;
    ball.speed = bowler_stats.pace_skill * 150.0 + dis(gen);
    ball.swing = bowler_stats.swing_skill * 10.0  + dis(gen) * 0.5;
    ball.spin  = bowler_stats.spin_skill  * 10.0  + dis(gen) * 0.5;

    double wide_prob = (1.0 - bowler_stats.line_accuracy) * 0.30;
    ball.is_wide = (dis_prob(gen) < wide_prob);

    return ball;
}

BattingResult Player::calculateBatting(const BallData& incoming_ball, const PlayerStats& batter_stats) {
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<> dis_quarter(0, 3);
    std::uniform_real_distribution<> dis_prob(0.0, 1.0);

    BattingResult res;
    res.hit_quarter  = dis_quarter(gen);
    res.runs_scored  = 0;
    res.is_wicket    = false;

    double ball_threat = (incoming_ball.speed / 160.0) * 0.40
                       + (incoming_ball.swing  /  10.0) * 0.30
                       + (incoming_ball.spin   /  10.0) * 0.30;
    ball_threat = std::max(0.0, std::min(1.0, ball_threat));

    double batter_skill = batter_stats.power_hitting * 0.50
                        + batter_stats.shot_selection * 0.50;
    batter_skill = std::max(0.0, std::min(1.0, batter_skill));

    double advantage = batter_skill - ball_threat;

    double wicket_prob = wicket_prob_modifier
                       * (1.0 + ball_threat * 0.60 - batter_skill * 0.40);
    wicket_prob = std::max(0.01, std::min(0.50, wicket_prob));
    res.is_wicket = (dis_prob(gen) < wicket_prob);

    double shift = advantage * 0.20;
    double p_dot  = std::max(0.10, std::min(0.65, 0.38 - shift));
    double p_one  = 0.28;
    double p_two  = 0.14;
    double p_three = 0.04;
    double p_four = std::max(0.04, std::min(0.25, 0.10 + shift * 0.75));

    double roll = dis_prob(gen);
    if      (roll < p_dot)                                     res.runs_scored = 0;
    else if (roll < p_dot + p_one)                             res.runs_scored = 1;
    else if (roll < p_dot + p_one + p_two)                     res.runs_scored = 2;
    else if (roll < p_dot + p_one + p_two + p_three)           res.runs_scored = 3;
    else if (roll < p_dot + p_one + p_two + p_three + p_four)  res.runs_scored = 4;
    else                                                        res.runs_scored = 6;

    if (res.is_wicket) res.runs_scored = 0;

    res.hit_ball.speed = incoming_ball.speed * (batter_stats.power_hitting > 0 ? batter_stats.power_hitting : 1.0);
    res.hit_ball.swing = 0.0;
    res.hit_ball.spin  = 0.0;

    return res;
}

bool Player::calculateFielding(const BallData& hit_ball, const PlayerStats& fielder_stats, int hit_quarter, int fielding_quarter) {
    if (hit_quarter != fielding_quarter) return false;
    
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<> dis(0.0, 1.0);
    
    double speed_modifier = (hit_ball.speed > 130.0) ? 0.7 : 1.0;
    double catch_chance = fielder_stats.catching_efficiency * 0.001 * speed_modifier;
    
    return (catch_chance > 0.0 && dis(gen) < catch_chance);
}

void Player::fielderThreadLoop() {
    std::random_device rd;
    std::mt19937 gen(rd());

    // 1. Fielder Sequence: Synchronize on pitch events and evaluate catch mechanics
    while (context->match_active) {
        ddReq(DeadlockState::RES_FIELD);
        pthread_mutex_lock(&context->field_mutex);
        ddAcq(DeadlockState::RES_FIELD);

        while (!context->ball_in_air && context->match_active) {
            ddCondWaitEnter(DeadlockState::RES_FIELD);
            pthread_cond_wait(&context->field_cv, &context->field_mutex);
            ddCondWaitExit(DeadlockState::RES_FIELD);
        }

        if (!context->match_active) {
            ddRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }

        if (!context->ball_dead && !context->is_wicket_this_ball) {
            bool caught = calculateFielding(context->current_ball, stats, context->hit_quarter, fielding_quarter);

            if (caught) {
                context->is_wicket_this_ball = true;
                context->is_caught_this_ball = true;
                context->ball_dead = true; 
                context->runs_scored_this_ball = 0;
                std::cout << "Field - " << name << ": Catch completed.\n";
            }
        }

        context->fielders_pending--;

        if (context->fielders_pending == 0) {
            context->ball_dead = true;
            pthread_cond_broadcast(&context->umpire_cv);
        }

        while (context->ball_in_air && context->match_active) {
            ddCondWaitEnter(DeadlockState::RES_FIELD);
            pthread_cond_wait(&context->umpire_cv, &context->field_mutex);
            ddCondWaitExit(DeadlockState::RES_FIELD);
        }
        
        if(!context->match_active){
            ddRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }
        
        context->fielders_ready++;
        
        if (context->fielders_ready == 10){
            pthread_cond_broadcast(&context->umpire_cv);
        }
        
        ddRel(DeadlockState::RES_FIELD);
        pthread_mutex_unlock(&context->field_mutex);
    }
}

void Player::batsmanThreadLoop(){
    // 2. Batsman Sequence: Isolate striker, face delivery, and process batting physics
    while (context && context->match_active) {
        ddReq(DeadlockState::RES_ROSTER);
        pthread_mutex_lock(&context->roster_mutex);
        ddAcq(DeadlockState::RES_ROSTER);
        
        while (!is_striker && context->match_active){
            ddCondWaitEnter(DeadlockState::RES_ROSTER);
            pthread_cond_wait(&context->roster_cv, &context->roster_mutex);
            ddCondWaitExit(DeadlockState::RES_ROSTER);
        }
        ddRel(DeadlockState::RES_ROSTER);
        pthread_mutex_unlock(&context->roster_mutex);
        
        if (!context->match_active) break;
        
        ddReq(DeadlockState::RES_PITCH);
        pthread_mutex_lock(&context->pitch_mutex);
        ddAcq(DeadlockState::RES_PITCH);
        
        while (context->match_active && is_striker && !context->ball_delivered) {
            ddCondWaitEnter(DeadlockState::RES_PITCH);
            pthread_cond_wait(&context->pitch_cv, &context->pitch_mutex);
            ddCondWaitExit(DeadlockState::RES_PITCH);
        }
        
        if (!context->match_active) {
            ddRel(DeadlockState::RES_PITCH);
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }

        if (!is_striker) {
            ddRel(DeadlockState::RES_PITCH);
            pthread_mutex_unlock(&context->pitch_mutex);
            continue;
        }

        context->ball_delivered = false;
        ddRel(DeadlockState::RES_PITCH);
        pthread_mutex_unlock(&context->pitch_mutex);

        ddReq(DeadlockState::RES_FIELD);
        pthread_mutex_lock(&context->field_mutex);
        ddAcq(DeadlockState::RES_FIELD);

        if (context->current_ball.is_wide) {
            std::cout << "Bat - " << name << ": Wide delivery processed. Skipping shot.\n";
            context->is_wicket_this_ball   = false;
            context->runs_scored_this_ball = 1; 
            context->hit_quarter           = -1;
            context->fielders_pending      = 10;
            context->fielders_ready        = 0;
            context->ball_dead             = true; 
            context->ball_in_air           = true;
            pthread_cond_broadcast(&context->field_cv);
            ddRel(DeadlockState::RES_FIELD);
            pthread_mutex_unlock(&context->field_mutex);
            continue;
        }

        BattingResult b_result = calculateBatting(context->current_ball, stats);
        context->current_ball            = b_result.hit_ball;
        context->hit_quarter             = b_result.hit_quarter;
        context->is_wicket_this_ball     = b_result.is_wicket;
        context->runs_scored_this_ball   = b_result.runs_scored;

        context->fielders_pending = 10;
        context->fielders_ready   = 0;
        context->ball_dead        = b_result.is_wicket;
        context->ball_in_air      = true;
        
        std::cout << "Bat - " << name << ": Contact established (Wicket: " << b_result.is_wicket << ", Runs: " << b_result.runs_scored << ").\n";
        pthread_cond_broadcast(&context->field_cv);
        
        ddRel(DeadlockState::RES_FIELD);
        pthread_mutex_unlock(&context->field_mutex);
    }
}

Batsman::Batsman(const std::string& name, double strike_rate, double avg,
                 int expected_balls, int thread_priority, bool is_death_specialist, const PlayerStats& stats)
    : Player(name, PlayerRole::BATSMAN, strike_rate, avg, expected_balls, thread_priority, is_death_specialist, stats) {}

void Batsman::play() {}
void Batsman::threadLoop() {
    if (is_fielding_team){
        fielderThreadLoop();
    } else {
        batsmanThreadLoop();
    }
}

Bowler::Bowler(const std::string& name, PlayerRole role, double strike_rate, double avg,
               int expected_balls, double economy, int max_overs,
               int thread_priority, bool is_death_specialist, const PlayerStats& stats)
    : Player(name, role, strike_rate, avg, expected_balls, thread_priority, is_death_specialist, stats),
      economy(economy), max_overs(max_overs) {}

double Bowler::getEconomy() const { return economy; }
int Bowler::getMaxOvers() const { return max_overs; }
int Bowler::getOversBowled() const { return overs_bowled; }
int Bowler::getRunsConceded() const { return runs_conceded; }
int Bowler::getWicketsTaken() const { return wickets_taken; }

void Bowler::addOverBowled(int runs_in_over) {
    if (overs_bowled < max_overs) {
        overs_bowled++;
        runs_conceded += runs_in_over;
    }
}
void Bowler::addWicket() { wickets_taken++; }
void Bowler::play() {}

void Bowler::threadLoop() {
    // 3. Bowler Sequence: Thread multiplexes behavior depending on team phase
    if (!is_fielding_team){
        batsmanThreadLoop();
        return;
    }
    if (!is_currently_bowling){
        fielderThreadLoop();
        return;
    }

    while (context && context->match_active) {
        ddReq(DeadlockState::RES_PITCH);
        pthread_mutex_lock(&context->pitch_mutex);
        ddAcq(DeadlockState::RES_PITCH);
        
        while (!context->bowler_turn && context->match_active) {
            ddCondWaitEnter(DeadlockState::RES_PITCH);
            pthread_cond_wait(&context->pitch_cv, &context->pitch_mutex);
            ddCondWaitExit(DeadlockState::RES_PITCH);
        }
        
        if (!context->match_active) {
            ddRel(DeadlockState::RES_PITCH);
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }
        
        context->bowler_turn = false;
        context->current_ball= calculateBowling(stats);
        context->ball_delivered = true;
        
        std::cout << "Bowl - " << name << ": Ball delivered.\n";
        pthread_cond_broadcast(&context->pitch_cv);
        ddRel(DeadlockState::RES_PITCH);
        pthread_mutex_unlock(&context->pitch_mutex);
    }
}