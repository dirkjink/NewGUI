/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// The application's side of remote control (specification 20.7): a thread
// that accepts connections on the socket and passes their scripting
// messages to the application.


#include <atomic>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <thread>

#include <libngui/Error.hpp>
#include <libngui/Message.hpp>
#include <libngui/Messenger.hpp>

#include <libngui/private/remote/LocalSocket.hpp>


namespace ngui::remote::detail {


// Whether \a what is a scripting command remote control passes on.
bool IsRemoteCommand(std::uint32_t what);

// A new token: 64 hexadecimal digits from the system's random source.
std::expected<std::string, Error> NewToken();

// Makes the token file \a path (replacing an old one) readable by the user
// only: mode 0600, on Windows an access list with only the user.
std::expected<void, Error> WriteToken(const std::filesystem::path& path,
	std::string_view token);

// The token in \a path; NotFound without the file, BadData unless it holds
// exactly a token's 64 characters.
std::expected<std::string, Error> ReadToken(const std::filesystem::path& path);


class RemoteServer {
public:
	// Listens at \a path and passes requests to \a application.
	static	std::expected<std::unique_ptr<RemoteServer>, Error> Start(
									const std::filesystem::path& path,
									const BMessenger& application);
								~RemoteServer();
									// stops the thread and removes the socket

			const std::filesystem::path& Path() const;

private:
								RemoteServer(std::filesystem::path path, std::string token,
									Socket listener, BMessenger application);
			void				_Run();
			bool				_Welcome(Socket& connection);
			void				_Serve(Socket& connection);
			std::expected<BMessage, Error> _AskApplication(BMessage request);

			std::filesystem::path fPath;
			std::string			fToken;
			Socket				fListener;
			BMessenger			fApplication;
			std::atomic<bool>	fStop = false;
			std::thread			fThread;
};


} // namespace ngui::remote::detail
