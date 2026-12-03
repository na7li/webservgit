#ifndef SERVERCONFIG_HPP
# define SERVERCONFIG_HPP

# include <string>
# include <vector>
# include <map>

# include "Location.hpp"

// One "server { ... }" block from the config file.
// Person A fills this. Person B reads it when building a response.
struct ServerConfig
{
	std::string					_host;					// e.g. "127.0.0.1"
	int							_port;					// e.g. 8080
	std::vector<std::string>	_serverNames;			// e.g. ["example.com"]
	std::map<int, std::string>	_errorPages;			// e.g. {404: "/errors/404.html"}
	size_t						_clientMaxBodySize;		// max request body in bytes
	std::vector<Location>		_locations;				// the location blocks

	ServerConfig();								// sets sane defaults
};

#endif