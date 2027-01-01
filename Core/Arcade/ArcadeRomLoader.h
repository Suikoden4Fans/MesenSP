#pragma once
#include "pch.h"
#include "Arcade/ArcadeGameList.h"

class ArchiveReader;
struct ArchiveFileInfo;

//The content of a game's files, in the place where the board has them
struct ArcadeRomSet
{
	const ArcadeGameTable* Table = nullptr;
	const ArcadeGameInfo* Game = nullptr;
	vector<uint8_t> Regions[(int)ArcadeRegion::Count];
	uint32_t UsedSize[(int)ArcadeRegion::Count] = {}; //Without the empty end of the memory

	vector<uint8_t>& GetRegion(ArcadeRegion region) { return Regions[(int)region]; }
	uint32_t GetUsedSize(ArcadeRegion region) { return UsedSize[(int)region]; }
};

//Opens the files of the arcade games: one .zip (or .7z) file for each game, as MAME uses them. The game is recognized by the checksums
//of the files in it. Versions of a game often only contain the files that are different: the others are in the .zip file of the main
//version, in the same folder.
class ArcadeRomLoader
{
private:
	struct Archive
	{
		unique_ptr<ArchiveReader> Reader;
		vector<ArchiveFileInfo> Files;
	};

	struct Match
	{
		const ArcadeGameTable* Table = nullptr;
		const ArcadeGameInfo* Game = nullptr;
	};

	static vector<const ArcadeGameTable*> GetTables();
	static vector<const ArcadeRomPart*> GetFiles(const ArcadeGameTable& table, const ArcadeGameInfo& game);
	static Archive OpenArchive(const string& path);
	static Match FindGame(Archive& archive, string name);
	static const ArchiveFileInfo* FindFile(Archive& archive, const ArcadeRomPart& file, bool byName);
	static bool LoadRegions(ArcadeRomSet& set, unordered_map<string, vector<uint8_t>>& files);
	static string GetFileKey(const ArcadeRomPart& file);

	static string _lastError;

public:
	//Returns the name of the game in this file, or an empty string
	static string GetGameTitle(ArchiveReader& reader, const string& path);

	//Returns null when the file isn't an arcade game, or when files are missing
	static unique_ptr<ArcadeRomSet> Load(const string& path, bool& isArcadeGame);

	//Why the last game couldn't be loaded (and forgets it): its file, the file of the main version if it's the one that is missing, and the
	//missing files, separated by tabs. Empty if there was no error.
	static string TakeLastError();
};
