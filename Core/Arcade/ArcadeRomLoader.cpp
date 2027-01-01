#include "pch.h"
#include "Arcade/ArcadeRomLoader.h"
#include "Arcade/Cps1/Cps1GameConfig.h"
#include "Shared/MessageManager.h"
#include "Utilities/ArchiveReader.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/StringUtilities.h"

vector<const ArcadeGameTable*> ArcadeRomLoader::GetTables()
{
	return { &Cps1GameConfig::GameTable };
}

string ArcadeRomLoader::GetFileKey(const ArcadeRomPart& file)
{
	return HexUtilities::ToHex(file.Crc, true) + file.File;
}

//The files of a game, without the other parts of the same file
vector<const ArcadeRomPart*> ArcadeRomLoader::GetFiles(const ArcadeGameTable& table, const ArcadeGameInfo& game)
{
	vector<const ArcadeRomPart*> files;
	unordered_set<string> known;
	for(int16_t number : game.Regions) {
		if(number >= 0) {
			const ArcadeRomRegion& region = table.Regions[number];
			for(int i = 0; i < region.PartCount; i++) {
				const ArcadeRomPart& part = table.Parts[region.FirstPart + i];
				if(known.insert(GetFileKey(part)).second) {
					files.push_back(&part);
				}
			}
		}
	}
	return files;
}

ArcadeRomLoader::Archive ArcadeRomLoader::OpenArchive(const string& path)
{
	Archive archive;
	archive.Reader = ArchiveReader::GetReader(path);
	if(archive.Reader) {
		archive.Files = archive.Reader->GetFileInfo();
	}
	return archive;
}

const ArchiveFileInfo* ArcadeRomLoader::FindFile(Archive& archive, const ArcadeRomPart& file, bool byName)
{
	for(const ArchiveFileInfo& entry : archive.Files) {
		if(entry.Size == file.FileSize) {
			if(byName ? StringUtilities::ToLower(FolderUtilities::GetFilename(entry.Name, true)) == file.File : entry.Crc == file.Crc) {
				return &entry;
			}
		}
	}
	return nullptr;
}

ArcadeRomLoader::Match ArcadeRomLoader::FindGame(Archive& archive, string name)
{
	name = StringUtilities::ToLower(name);

	Match best;
	uint32_t bestScore = 0;
	for(const ArcadeGameTable* table : GetTables()) {
		for(uint32_t i = 0; i < table->GameCount; i++) {
			const ArcadeGameInfo& game = table->Games[i];
			vector<const ArcadeRomPart*> files = GetFiles(*table, game);
			bool isNamed = name == game.Name;

			uint32_t found = 0;
			uint32_t foundByName = 0;
			for(const ArcadeRomPart* file : files) {
				if(FindFile(archive, *file, false)) {
					found++;
				} else if(isNamed && FindFile(archive, *file, true)) {
					foundByName++;
				}
			}

			uint32_t score = 0;
			if(found == files.size()) {
				//All the files are there (several versions can be in the same archive)
				score = 30000 + (isNamed ? 2 : 0) + (game.Parent[0] == 0 ? 1 : 0);
			} else if(isNamed && found > 0) {
				score = 20000;
			} else if(found > 0) {
				score = 10000 + found;
			} else if(foundByName > files.size() / 2) {
				//Changed files, with the same names
				score = 1 + foundByName;
			}

			if(score > bestScore) {
				bestScore = score;
				best.Table = table;
				best.Game = &game;
			}
		}
	}
	return best;
}

string ArcadeRomLoader::GetGameTitle(ArchiveReader& reader, const string& path)
{
	Archive archive;
	archive.Files = reader.GetFileInfo();
	Match match = FindGame(archive, FolderUtilities::GetFilename(path, false));
	return match.Game ? match.Game->Title : "";
}

bool ArcadeRomLoader::LoadRegions(ArcadeRomSet& set, unordered_map<string, vector<uint8_t>>& files)
{
	for(int i = 0; i < (int)ArcadeRegion::Count; i++) {
		if(set.Game->Regions[i] < 0) {
			continue;
		}

		const ArcadeRomRegion& region = set.Table->Regions[set.Game->Regions[i]];
		vector<uint8_t>& memory = set.Regions[i];
		memory.assign(region.Size, region.FillValue);
		for(int j = 0; j < region.PartCount; j++) {
			const ArcadeRomPart& part = set.Table->Parts[region.FirstPart + j];
			vector<uint8_t>& file = files[GetFileKey(part)];
			if((uint64_t)part.Source + part.Length > file.size()) {
				return false;
			}

			uint32_t target = part.Offset;
			for(uint32_t pos = 0; pos < part.Length; pos += part.Group) {
				for(uint32_t k = 0; k < part.Group; k++) {
					uint32_t addr = target + (part.Swap ? part.Group - 1 - k : k);
					if(addr < memory.size()) {
						memory[addr] = file[part.Source + pos + k];
					}
				}
				target += part.Group + part.Skip;
			}
			set.UsedSize[i] = std::max(set.UsedSize[i], std::min<uint32_t>(target, region.Size));
		}
	}
	return true;
}

string ArcadeRomLoader::_lastError;

string ArcadeRomLoader::TakeLastError()
{
	string error = std::move(_lastError);
	_lastError.clear();
	return error;
}

unique_ptr<ArcadeRomSet> ArcadeRomLoader::Load(const string& path, bool& isArcadeGame)
{
	Archive archives[2];
	archives[0] = OpenArchive(path);
	Match match = FindGame(archives[0], FolderUtilities::GetFilename(path, false));
	isArcadeGame = match.Game != nullptr;
	if(!isArcadeGame) {
		return nullptr;
	}

	unique_ptr<ArcadeRomSet> set(new ArcadeRomSet());
	set->Table = match.Table;
	set->Game = match.Game;

	bool isMainVersion = match.Game->Parent[0] == 0;
	vector<const ArcadeRomPart*> files = GetFiles(*match.Table, *match.Game);

	//The files that aren't in the archive of a version are in the one of the main version
	bool isComplete = std::all_of(files.begin(), files.end(), [&](const ArcadeRomPart* file) { return FindFile(archives[0], *file, false) != nullptr; });
	if(!isMainVersion && !isComplete) {
		string parentPath = FolderUtilities::CombinePath(FolderUtilities::GetFolderName(path), match.Game->Parent);
		archives[1] = OpenArchive(parentPath + ".zip");
		if(archives[1].Files.empty()) {
			archives[1] = OpenArchive(parentPath + ".7z");
		}
	}

	//Find each file by its checksum, then by its name (changed games)
	unordered_map<string, vector<uint8_t>> content;
	vector<string> missingFiles;
	vector<uint32_t> indexes[2];
	vector<string> keys[2];
	uint32_t changedFiles = 0;
	for(const ArcadeRomPart* file : files) {
		const ArchiveFileInfo* entry = nullptr;
		for(int i = 0; i < 4 && !entry; i++) {
			int source = i & 0x01;
			bool byName = i >= 2;
			entry = FindFile(archives[source], *file, byName);
			if(entry) {
				indexes[source].push_back(entry->Index);
				keys[source].push_back(GetFileKey(*file));
				changedFiles += byName ? 1 : 0;
			}
		}
		if(!entry) {
			missingFiles.push_back(file->File);
		}
	}

	for(int i = 0; i < 2; i++) {
		if(!indexes[i].empty()) {
			vector<vector<uint8_t>> data = archives[i].Reader->ExtractFiles(indexes[i]);
			for(size_t j = 0; j < data.size(); j++) {
				if(data[j].empty()) {
					missingFiles.push_back(keys[i][j].substr(8));
				}
				content[keys[i][j]] = std::move(data[j]);
			}
		}
	}

	MessageManager::Log("------------------------------");
	MessageManager::Log(string("Arcade game: ") + match.Game->Title + " [" + match.Game->Name + "]");
	MessageManager::Log(string("Company: ") + match.Game->Company + ", " + match.Game->Year);
	if(!missingFiles.empty()) {
		string list;
		for(string& file : missingFiles) {
			list += (list.empty() ? "" : ", ") + file;
		}
		MessageManager::Log("Missing files: " + list + (isMainVersion ? "" : string(" (main version: ") + match.Game->Parent + ".zip)"));
		bool needsMainVersion = !isMainVersion && archives[1].Files.empty();
		_lastError = FolderUtilities::GetFilename(path, true) + "\t" + (needsMainVersion ? string(match.Game->Parent) + ".zip" : "") + "\t" + list;
		return nullptr;
	}

	if(changedFiles) {
		MessageManager::Log("Files with a different content: " + std::to_string(changedFiles));
	}
	MessageManager::Log("------------------------------");

	if(!LoadRegions(*set, content)) {
		return nullptr;
	}
	return set;
}
