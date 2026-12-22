// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_CLIPPROCESSOR_H_
#define _DBM_CLIPPROCESSOR_H_

#include "OscProcessor.h"


/**
 * Processes all commands related to clips.
 */
class ClipProcessor : public OscProcessor
{
public:
	ClipProcessor(Model& aModel);

	void Process(std::deque<std::string>& path) noexcept override;

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		Process(path, static_cast<double> (value));
	};

	void Process(std::deque<std::string>& path, double value) noexcept override;
	void Process(std::deque<std::string>& path, const std::string& value) noexcept override;

	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};

private:
	/**
	 * Notes which start slightly before a step belong to it, relative to the step length. Must be identical
	 * to STEP_EPSILON in the class CursorClipImpl of the Java code.
	 */
	static constexpr double STEP_EPSILON{ 0.001 };

	void SetColorOfClip(ReaProject* project, MediaItem* item, const std::string& value) noexcept;
	void SetNameOfClip(ReaProject* project, MediaItem* item, const std::string& value) noexcept;
	void SetRangeOfClip(ReaProject* project, MediaItem* item, double start, double end) noexcept;
	void TransposeClip(ReaProject* project, MediaItem* clip, int transpose) noexcept;
	void ClearNotes(ReaProject* project, MediaItem* item, int channel, int pitch) noexcept;
	bool ClearNote(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength) noexcept;
	bool ClearNotesAtPosition(ReaProject* project, MediaItem* item, int channel, double position, double stepLength) noexcept;
	bool MoveNoteY(ReaProject* project, MediaItem* item, int channel, int pitch, int newPitch, double position, double stepLength) noexcept;
	bool DeleteNotes(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength, const char* undoText) noexcept;
	bool UpdateNote(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength, double length, int velocity, bool isMuted) noexcept;
	double GetPPQPosition(ReaProject* project, MediaItem* item, MediaItem_Take* take, double position) noexcept;
	std::vector<int> GetNotesInStep(ReaProject* project, MediaItem* item, MediaItem_Take* take, int channel, int pitch, double position, double stepLength) noexcept;
};

#endif /* _DBM_CLIPPROCESSOR_H_ */
