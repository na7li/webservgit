#ifndef LOCATION_HPP
# define LOCATION_HPP

# include <string>
# include <vector>

// One "location /path { ... }" block inside a server.
// Person A fills this from the config file. Person B reads it when building a response.
struct Location
{
	std::string					_path;				// e.g. "/images"
	std::string					_root;				// folder on disk this maps to
	std::string					_index;				// default file, e.g. "index.html"
	bool						_autoindex;			// list directory if no index?
	std::vector<std::string>	_allowedMethods;	// e.g. ["GET", "POST"]
	int							_redirectCode;		// 0 = no redirect, else 301/302...
	std::string					_redirectUrl;		// target when _redirectCode != 0
	std::string					_uploadPath;		// where POST uploads are stored
	std::string					_cgiExtension;		// e.g. ".py"
	std::string					_cgiPath;			// e.g. "/usr/bin/python3"
	size_t						_clientMaxBodySize;

	Location();									// sets sane defaults (_autoindex=false, _redirectCode=0)
};

#endif