// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_BACKENDFUNCTIONS_H_
#define _DBM_BACKENDFUNCTIONS_H_

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>


/**
 * The functions which are called from the Java side, either via JNI or via messages from the Java process. Can be
 * called from any thread.
 */
namespace BackendFunctions
{
	void ProcessNoArg(const std::string& processor, const std::string& command);
	void ProcessStringArg(const std::string& processor, const std::string& command, const std::string& value);
	void ProcessStringArgs(const std::string& processor, const std::string& command, std::vector<std::string>& values);
	void ProcessIntArg(const std::string& processor, const std::string& command, int value);
	void ProcessDoubleArg(const std::string& processor, const std::string& command, double value);
	void EnableUpdates(const std::string& processor, bool enable);
	void DelayUpdates(const std::string& processor);
	void ProcessMidiArg(int deviceID, int status, int data1, int data2);

	std::map<int, std::string> GetMidiInputs();
	std::map<int, std::string> GetMidiOutputs();
	bool OpenMidiInput(int deviceID);
	bool OpenMidiOutput(int deviceID) noexcept;
	void CloseMidiInput(int deviceID);
	void CloseMidiOutput(int deviceID) noexcept;
	void SendMidiData(int deviceID, std::vector<std::uint8_t> data);
	// Must always be called from the same thread
	void FetchIncomingMidi(const std::function<void(int, const unsigned char*, int)>& handler);

	void SetNoteInputFilters(int deviceID, int noteInputIndex, const std::vector<std::string>& filters);
	void SetNoteInputKeyTranslationTable(int deviceID, int noteInputIndex, const std::array<int, 128>& table);
	void SetNoteInputVelocityTranslationTable(int deviceID, int noteInputIndex, const std::array<int, 128>& table);
}

#endif /* _DBM_BACKENDFUNCTIONS_H_ */
