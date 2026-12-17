/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

// thx ayugram

#pragma once

#include "window/window_session_controller.h"
#include "base/qthelp_regex.h"
#include <random>
#include <vector>

namespace DHUrlHandlers
{

using Match = qthelp::RegularExpressionMatch;

bool HandleSomeText(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context);

bool HandleNothing(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context);

bool ResolveUser(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context);

}
