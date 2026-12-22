// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_PARAMETER_H_
#define _DBM_PARAMETER_H_

#include <string>

#include "ReaperUtils.h"


/**
 * Encapsulates Reaper C functions for parameters.
 */
class Parameter
{
public:
	std::string name;
	double value{ 0.0 };
	double modulatedValue{ -1.0 };
	std::string valueStr;
	int numberOfSteps{ -1 };


	Parameter(const char* prefixPath, const int index) noexcept;

	void CollectData(std::ostringstream& ss, MediaTrack* track, const int& deviceIndex, const GUID* deviceID, const bool& slowUpdate, const bool& dump);
	void CollectData(std::ostringstream& ss, MediaTrack* track, const int& deviceIndex, const int& paramIndex, const GUID* deviceID, const bool& slowUpdate, const bool& dump);
	void ClearData(std::ostringstream& ss, const bool& dump);

	static bool IsModulated(MediaTrack* track, int deviceIndex, int paramIndex) noexcept;
	static void SetValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept;

private:
	static double GetBaseValue(MediaTrack* track, int deviceIndex, int paramIndex) noexcept;
	static double NormalizeValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept;
	static double DenormalizeValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept;

	const int parameterIndex;
	bool isModulated{ false };

	// The parameter which was read on the last call
	MediaTrack* currentTrack{ nullptr };
	int currentDeviceIndex{ -1 };
	GUID currentDeviceID{};
	int currentParamIndex{ -1 };

	std::string addressName;
	std::string addressValue;
	std::string addressValueStr;
	std::string addressModulated;
	std::string addressNumberOfSteps;
};

#endif /* _DBM_PARAMETER_H_ */
