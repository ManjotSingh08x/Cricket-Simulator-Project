#ifndef LOADER_HPP
#define LOADER_HPP

#include "player.hpp"
#include <vector>
#include <string>

class TeamLoader {
public:
    static bool load(const std::string& filepath, std::vector<Player*>& players);

private:
    static Player* parsePlayer(const std::vector<std::string>& lines);
    static std::string trim(const std::string& str);
    static std::string getValue(const std::string& line);
};

#endif // LOADER_HPP
