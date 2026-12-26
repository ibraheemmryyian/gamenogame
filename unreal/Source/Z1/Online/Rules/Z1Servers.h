// Finding other servers, as plain C++: typed addresses, saved favourites and what a server says about itself.
// Port of client/src/servers.js.
#pragma once

#include <string>
#include <vector>

namespace z1::servers
{
constexpr int MaxSaved = 30;

struct Address { bool Ok = false; std::string Origin, Host, Ws; };
// "1.2.3.4:3000", "game.example.com", "http://x:3000/", "ws://x:3000/ws"
Address ParseAddress(const std::string& Text);

struct Saved { std::string Origin, Name; };
struct Favourites
{
	std::vector<Saved> List;                     // newest first
	bool Has(const std::string& Origin) const;
	bool Add(const std::string& Origin, const std::string& Name = "");
	void Remove(const std::string& Origin);
	bool Rename(const std::string& Origin, const std::string& Name);
	// one "origin<tab>name" line each
	std::string Write() const;
	void Read(const std::string& Text);
};

struct Info
{
	bool Ok = false, Locked = false;
	std::string Why, Name, Motd, Registry;
	int Players = 0, MaxPlayers = 0;
	int Ms = -1;                                 // -1: from the public list, not timed
};
std::string PlayersText(const Info& I);
// the one line under a server's name; null while it is still being asked
std::string Facts(const Info* I);
}
