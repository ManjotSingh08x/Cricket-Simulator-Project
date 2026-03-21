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
void Player::setFieldingQuarter(int quarter) { fielding_quarter = quarter; }
void Player::setCurrentlyBowling(bool status) { is_currently_bowling = status; }
void Player::setStriker(bool status) { is_striker = status; }
void Player::setOut(bool out) { is_out = out; }
void Player::setIsFieldingTeam(bool status) { is_fielding_team = status; }
void Player::setWicketProbModifier(double modifier) {wicket_prob_modifier = modifier;}

void Player::startThread() {
    pthread_create(&thread_id, nullptr, Player::threadEntry, this);
}

void Player::joinThread() {
    pthread_join(thread_id, nullptr);
}

void* Player::threadEntry(void* arg) {
    Player* player = static_cast<Player*>(arg);
    player->threadLoop();
    return nullptr;
}

BallData Player::calculateBowling(const PlayerStats& bowler_stats) {
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<> dis(-5.0, 5.0);

    BallData ball;
    ball.speed = bowler_stats.pace_skill + dis(gen);
    ball.swing = bowler_stats.swing_skill + dis(gen);
    ball.spin = bowler_stats.spin_skill + dis(gen);

    return ball;
}

BattingResult Player::calculateBatting(const BallData& incoming_ball, const PlayerStats& batter_stats) {
    thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<> dis_quarter(0, 3);
    std::uniform_real_distribution<> dis_prob(0.0, 1.0);

    BattingResult res;
    res.hit_quarter = dis_quarter(gen);

    double miss_prob = 0.0005 / (batter_stats.batting > 0 ? batter_stats.batting : 1.0);
    res.is_wicket = (dis_prob(gen) < miss_prob);

    res.hit_ball.speed = incoming_ball.speed * (batter_stats.power_hitting > 0 ? batter_stats.power_hitting : 1.0);
    res.hit_ball.swing = 0.0;
    res.hit_ball.spin = 0.0;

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
    std::uniform_real_distribution<> dis(0.0, 1.0);

    while (context->match_active) {
        pthread_mutex_lock(&context->field_mutex);
        std::cout << name << " is waiting for the ball to come into play." << std::endl;

        while (!context->ball_in_air && context->match_active) {
            pthread_cond_wait(&context->field_cv, &context->field_mutex);
        }

        if (!context->match_active) {
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }

        std::cout << name << " is attempting to field the ball." << std::endl;

        if (!context->ball_dead && !context->is_wicket_this_ball) {
            bool caught = calculateFielding(context->current_ball, stats, context->hit_quarter, fielding_quarter);

            if (caught) {
                std::cout << name << " has taken a catch!" << std::endl;
                context->is_wicket_this_ball = true;
                context->ball_dead = true;
                context->runs_scored_this_ball = 0;
            }
        }

        context->fielders_pending--;

        if (context->fielders_pending == 0) {
            if (!context->is_wicket_this_ball) {
                context->runs_scored_this_ball = (dis(gen) > 0.5) ? 1 : 2;
                context->ball_dead = true;
                std::cout << "All fielders have finished their attempt. Runs awarded: " << context->runs_scored_this_ball << std::endl;
            }
            pthread_cond_broadcast(&context->umpire_cv);
        }

        while (context->ball_in_air && context->match_active) {
            pthread_cond_wait(&context->umpire_cv, &context->field_mutex);
        }

        if (!context->match_active) {
            pthread_mutex_unlock(&context->field_mutex);
            break;
        }

        context->fielders_ready++;

        if (context->fielders_ready == 10) {
            std::cout << "All fielders are ready for the next delivery." << std::endl;
            pthread_cond_broadcast(&context->umpire_cv);
        }

        pthread_mutex_unlock(&context->field_mutex);
    }
}

void Player::batsmanThreadLoop() {
    while (context && context->match_active) {
        pthread_mutex_lock(&context->roster_mutex);
        std::cout << name << " is waiting for their turn at the crease." << std::endl;

        while (!is_striker && context->match_active) {
            pthread_cond_wait(&context->roster_cv, &context->roster_mutex);
        }
        pthread_mutex_unlock(&context->roster_mutex);

        if (!context->match_active) break;

        pthread_mutex_lock(&context->pitch_mutex);
        std::cout << name << " is ready at the crease." << std::endl;

        while ((!context->ball_delivered || !is_striker) && context->match_active) {
            pthread_cond_wait(&context->pitch_cv, &context->pitch_mutex);
        }

        if (!context->match_active) {
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }

        std::cout << name << " is facing the delivery." << std::endl;
        context->ball_delivered = false;
        pthread_mutex_unlock(&context->pitch_mutex);

        pthread_mutex_lock(&context->field_mutex);
        BattingResult b_result = calculateBatting(context->current_ball, stats);
        context->current_ball = b_result.hit_ball;
        context->hit_quarter = b_result.hit_quarter;
        context->is_wicket_this_ball = b_result.is_wicket;
        context->runs_scored_this_ball = 0;

        context->fielders_pending = 10;
        context->fielders_ready = 0;
        context->ball_dead = b_result.is_wicket;
        context->ball_in_air = true;

        std::cout << name << " has played the shot." << std::endl;
        pthread_cond_broadcast(&context->field_cv);

        pthread_mutex_unlock(&context->field_mutex);
    }
}

Batsman::Batsman(const std::string& name, double strike_rate, double avg,
                 int expected_balls, int thread_priority, bool is_death_specialist, const PlayerStats& stats)
    : Player(name, PlayerRole::BATSMAN, strike_rate, avg, expected_balls, thread_priority, is_death_specialist, stats) {}

int Batsman::getRunsScored() const { return runs_scored; }
int Batsman::getBallsFaced() const { return balls_faced; }

void Batsman::addRuns(int runs) { if (!is_out) runs_scored += runs; }
void Batsman::addBall() { if (!is_out) balls_faced++; }

void Batsman::play() {}

void Batsman::threadLoop() {
    if (is_fielding_team) {
        fielderThreadLoop();
    } else {
        batsmanThreadLoop();
    }
}

Bowler::Bowler(const std::string& name, double strike_rate, double avg,
               int expected_balls, double economy, int max_overs,
               int thread_priority, bool is_death_specialist, const PlayerStats& stats)
    : Player(name, PlayerRole::BOWLER, strike_rate, avg, expected_balls, thread_priority, is_death_specialist, stats),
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
    if (!is_fielding_team) {
        batsmanThreadLoop();
        return;
    }
    if (!is_currently_bowling) {
        fielderThreadLoop();
        return;
    }

    while (context && context->match_active) {
        pthread_mutex_lock(&context->pitch_mutex);
        std::cout << name << " is waiting for the signal to bowl." << std::endl;

        while (!context->bowler_turn && context->match_active) {
            pthread_cond_wait(&context->pitch_cv, &context->pitch_mutex);
        }

        if (!context->match_active) {
            pthread_mutex_unlock(&context->pitch_mutex);
            break;
        }

        std::cout << name << " is running in to deliver the ball." << std::endl;
        context->bowler_turn = false;
        context->current_ball = calculateBowling(stats);
        context->ball_delivered = true;

        pthread_cond_broadcast(&context->pitch_cv);
        pthread_mutex_unlock(&context->pitch_mutex);
    }
}