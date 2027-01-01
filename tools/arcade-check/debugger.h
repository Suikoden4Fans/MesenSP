//Uses the debugger like the application's windows do, while a game of tests/Arcade runs in its own thread

#pragma once

class DebuggerChecker
{
private:
	fs::path _folder;
	std::function<void(string, bool)> _check;

public:
	DebuggerChecker(fs::path folder, std::function<void(string, bool)> check)
	{
		_folder = folder;
		_check = check;
	}

	void Run()
	{
	}
};
