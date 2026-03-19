#include "loader.hpp"
#include <fstream>
#include <iostream>
#define pb push_back
using namespace std;

string load_teams::trim(const string& str) {
    int i = 0;
    int j = str.length() - 1;
    while (i <= j && (str[i] == ' ' || str[i] == '\t' || str[i] == '\n' || str[i] == '\r')) i++;
    while (j >= i && (str[j] == ' ' || str[j] == '\t' || str[j] == '\n' || str[j] == '\r')) j--;
    return str.substr(i, j - i + 1);
}

string load_teams::getValue(const string& line) {
    int pos = -1;
    for (size_t i = 0; i < line.length(); i++){
        if (line[i] == '='){
            pos = i;
            break;
        }
    }
    if (pos == -1) { return ""; }
    string value = line.substr(pos + 1);
    return trim(value);
}

Player* load_teams::parsePlayer(const vector<string>& lines) {
    string name, role_str;
    double strike_rate = 0.0, avg = 0.0, economy = 0.0;
    int expected_balls = 0, thread_priority = 5, max_overs = 0;
    bool is_death_specialist = false;
    PlayerStats stats;

    for (const auto& line : lines){
        string text = trim(line);

        if(text.empty() || text[0] == '#' || text[0] == '[') continue;
        if(text.find("name=") == 0) name = getValue(text);
        else if(text.find("role=") == 0) role_str = getValue(text);
        else if(text.find("strike_rate=") == 0) strike_rate = stod(getValue(text));
        else if(text.find("avg=") == 0) avg = stod(getValue(text));
        else if(text.find("expected_balls=") == 0) expected_balls = stoi(getValue(text));
        else if(text.find("thread_priority=") == 0) thread_priority = stoi(getValue(text));
        else if (text.find("is_death_specialist=") == 0){
            string val = getValue(text);
            is_death_specialist = (val == "true" || val == "1");
        }
        else if (text.find("economy=") == 0) economy = stod(getValue(text));
        else if (text.find("max_overs=") == 0) max_overs = stoi(getValue(text));
        else if (text.find("fitness=") == 0) stats.fitness = stod(getValue(text));
        else if (text.find("catching_efficiency=") == 0) stats.catching_efficiency = stod(getValue(text));
        else if (text.find("clutch_factor=") == 0) stats.clutch_factor = stod(getValue(text));
        else if (text.find("pressure_performance=") == 0) stats.pressure_performance = stod(getValue(text));
        else if (text.find("batting=") == 0) stats.batting = stod(getValue(text));
        else if (text.find("shot_selection=") == 0) stats.shot_selection = stod(getValue(text));
        else if (text.find("power_hitting=") == 0) stats.power_hitting = stod(getValue(text));
        else if (text.find("pace_skill=") == 0) stats.pace_skill = stod(getValue(text));
        else if (text.find("swing_skill=") == 0) stats.swing_skill = stod(getValue(text));
        else if (text.find("spin_skill=") == 0) stats.spin_skill = stod(getValue(text));
        else if (text.find("spin_quantity=") == 0) stats.spin_quantity = stod(getValue(text));
        else if (text.find("line_accuracy=") == 0) stats.line_accuracy = stod(getValue(text));
        else if (text.find("length_control=") == 0) stats.length_control = stod(getValue(text));
    }

    if (role_str == "BATSMAN" || role_str == "WICKETKEEPER"){
        return new Batsman(name, strike_rate, avg, expected_balls, thread_priority, is_death_specialist, stats);
    } 
    else if(role_str == "BOWLER" || role_str == "ALL_ROUNDER"){
        PlayerRole actual_role = (role_str == "ALL_ROUNDER") ? PlayerRole :: ALL_ROUNDER : PlayerRole :: BOWLER;
        return new Bowler(name, actual_role, strike_rate, avg, expected_balls, economy, max_overs, thread_priority, is_death_specialist, stats);
    }
    
    cerr << "Unknown player role: " << role_str << endl;
    return nullptr;
}

bool load_teams::load(const string& filepath, vector<Player*>& players){
    ifstream file(filepath);
    if (!file.is_open()){
        return false;
    }

    string line;
    vector<string> blocks;

    while(getline(file, line)){
        string str = trim(line);

        if (str == "" || str[0] == '#' || str.find("TEAM ") == 0) continue;

        if (str == "[player]"){
            if (!blocks.empty()) {
                Player* p = parsePlayer(blocks);
                if (p != NULL) players.pb(p);
                blocks.clear();
            }
            continue;
        }

        blocks.pb(str);
    }

    if(blocks.size() > 0){
        Player* p = parsePlayer(blocks);
        if (p != NULL) {
            players.push_back(p);
        }
    }

    if (players.size() > 0) return true;
    else return false;
}