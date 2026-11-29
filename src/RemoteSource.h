/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// The mark of the messages that come from another process through remote
// control (BMessage::IsSourceRemote()); the remote server sets it.


#include <ngui/Message.h>


namespace ngui {


struct RemoteSourceMark {
	static void Set(BMessage& message)
	{
		message.fFromRemote = true;
	}
};


} // namespace ngui
