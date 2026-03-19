#ifndef LOADER_HPP
#define LOADER_HPP

#include "player.hpp"
#include <string>
#include <vector>
using namespace std;

class load_teams{
private:
    static string trim(const string& str);
    static string getValue(const string& line);
    static Player* parsePlayer(const vector<string>& lines);

public:
    static bool load(const string& filepath, vector<Player*>& players);
};

#endif 