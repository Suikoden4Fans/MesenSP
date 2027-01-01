//The checks of n64-check features: see check.cpp
#pragma once

class FeatureChecks
{
private:
	fs::path _folder;
	fs::path _home;

public:
	FeatureChecks(fs::path folder, fs::path home) : _folder(folder), _home(home) {}

	int Run(vector<string> parts) { return 0; }
};
