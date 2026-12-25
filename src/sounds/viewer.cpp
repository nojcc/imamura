#include "sounds/viewer.h"

#include <algorithm>
#include <bit>

#include "drawing/canvas.h"
#include "imamura/video.h"

namespace Sounds {
namespace {

using namespace Imamura;
using Drawing::Canvas;
using Drawing::Color;
using Drawing::Shorten;

constexpr Color kBackground{22, 24, 32};
constexpr Color kWhite{240, 240, 240};
constexpr Color kGrey{130, 135, 150};
constexpr Color kDark{60, 64, 80};
constexpr Color kLit{255, 200, 60};
constexpr Color kBlue{90, 170, 255};

// A button that is held counts as pressed again after so many frames, and then every few.
constexpr int kRepeatStart = 24;
constexpr int kRepeatEvery = 6;

constexpr float kSecondsBeforeEnd = 4;

constexpr int kBarLeft = 20;
constexpr int kBarTop = 110;
constexpr int kBarWidth = kTopWidth - 2 * kBarLeft;
constexpr int kBarHeight = 14;

constexpr int kRows = 20;
constexpr int kRowHeight = 11;
constexpr int kListTop = 8;
constexpr int kPage = 10; // streams that the buttons for more go on
constexpr int kNameLength = 40;

void Fill(Canvas& canvas, int left, int top, int width, int height, const Color& color) {
    for (int y = top; y < top + height; y++) {
        for (int x = left; x < left + width; x++) {
            canvas.Set(x, y, color);
        }
    }
}

} // namespace

Viewer::Viewer(const Playlist& list, Player& player, int index)
    : list(list), player(player), top(kTopWidth * kTopHeight * 4), touch(kTouchWidth * kTouchHeight * 4) {
    Select(index);
}

void Viewer::RunFrame() {
    ReadInput();
    DrawTop();
    DrawTouch();
    ShowImages(top.data(), touch.data());
}

// Whether the button was pressed, or has been held long enough to count again.
bool Viewer::IsAsked(unsigned int button) const {
    const int frames = heldFrames[std::countr_zero(button)];
    return (pad.pressed & button) || (frames >= kRepeatStart && (frames - kRepeatStart) % kRepeatEvery == 0);
}

void Viewer::ReadInput() {
    ReadPad(&pad);
    for (int bit = 0; bit < 32; bit++) {
        const bool isHeld = pad.held >> bit & 1;
        const bool isPressed = pad.pressed >> bit & 1;
        heldFrames[bit] = isHeld && !isPressed ? heldFrames[bit] + 1 : 0;
    }
    const int change = IsAsked(kPadDown) - IsAsked(kPadUp) + kPage * (IsAsked(kPadRight) - IsAsked(kPadLeft));
    if (change != 0) {
        Select(index + change);
    }

    TouchState state;
    ReadTouch(&state);
    if (state.isTouched && !wasTouched && state.y >= kListTop) {
        const int row = GetFirstRow() + (state.y - kListTop) / kRowHeight;
        if (row < std::min(GetFirstRow() + kRows, list.GetCount())) {
            Select(row);
        }
    }
    wasTouched = state.isTouched;

    if (!problem.empty()) {
        return;
    }
    if (pad.pressed & kPadA) {
        if (player.GetStatus().hasEnded) {
            player.GoTo(0);
        } else {
            player.SetPaused(!player.GetStatus().isPaused);
        }
    }
    if (pad.pressed & kPadB) {
        const Assets::Stream& stream = player.GetStream();
        const unsigned before = static_cast<unsigned>(kSecondsBeforeEnd * static_cast<float>(stream.rate));
        player.GoTo(stream.length - std::min(before, stream.length));
    }
    if (pad.pressed & kPadY) {
        player.GoTo(0);
    }
}

// Starts again at the other end.
void Viewer::Select(int newIndex) {
    const int count = list.GetCount();
    index = (newIndex % count + count) % count;
    problem = player.Play(OpenSource(list.Get(index).path));
    if (!problem.empty()) {
        player.SetPaused(true); // the stream before, which would go on
    }
}

int Viewer::GetFirstRow() const {
    return std::clamp(index - kRows / 2, 0, std::max(0, list.GetCount() - kRows));
}

void Viewer::DrawTop() {
    Canvas canvas(top, kTopWidth);
    canvas.Clear(kBackground);
    const Playlist::Entry& entry = list.Get(index);
    canvas.Text(kBarLeft, 40, Shorten(entry.name, kBarWidth / Drawing::kCharacterWidth), kBlue);
    if (!problem.empty()) {
        canvas.Text(kBarLeft, 60, "It cannot be played: " + problem, kLit);
        return;
    }
    const Assets::Stream& stream = player.GetStream();
    const Player::Status status = player.GetStatus();
    canvas.Text(kBarLeft, 60, status.isBroken   ? "stopped, because the file cannot be read any further"
                              : status.hasEnded ? "at the end"
                              : status.isPaused ? "paused"
                                                : "playing", status.isBroken ? kLit : kWhite);

    const auto place = [&](unsigned sample) {
        return static_cast<int>(static_cast<unsigned long long>(sample) * kBarWidth / stream.length);
    };
    canvas.Text(kBarLeft, kBarTop - 14, FormatTime(stream.GetSeconds(status.position)), kWhite);
    const std::string end = FormatTime(stream.GetSeconds(stream.length));
    canvas.Text(kBarLeft + kBarWidth - static_cast<int>(end.size()) * Drawing::kCharacterWidth, kBarTop - 14, end,
                kWhite);
    Fill(canvas, kBarLeft, kBarTop, kBarWidth, kBarHeight, kDark);
    Fill(canvas, kBarLeft, kBarTop, place(status.position), kBarHeight, kBlue);
    std::string loop = "does not loop";
    if (stream.loops) {
        // What it repeats
        const int start = place(stream.loopStart);
        Fill(canvas, kBarLeft + start, kBarTop + kBarHeight + 2, kBarWidth - start, 3, kLit);
        loop = "loops from the end to " + FormatTime(stream.GetSeconds(stream.loopStart)) + ", so far " +
               std::to_string(status.loops) + (status.loops == 1 ? " time" : " times");
    }
    canvas.Text(kBarLeft, 140, loop, stream.loops ? kLit : kWhite);
    const unsigned channels = stream.GetChannelCount();
    canvas.Text(kBarLeft, 154, std::to_string(stream.rate) + " samples a second, " + std::to_string(channels) +
                                   (channels == 1 ? " channel" : " channels"), kWhite);
    canvas.Text(kBarLeft, 168, std::to_string(status.buffers) + " changes of the buffer, " +
                                   std::to_string(status.gaps) + (status.gaps == 1 ? " gap" : " gaps"),
                status.gaps ? kLit : kGrey);
    canvas.Text(kBarLeft, 200, "K  pause    J  4 seconds before the end    U  from the start", kGrey);
    canvas.Text(kBarLeft, 212, "up, down  other streams    left, right  10 further", kGrey);
}

void Viewer::DrawTouch() {
    Canvas canvas(touch, kTouchWidth);
    canvas.Clear(kBackground);
    const int first = GetFirstRow();
    for (int i = first; i < std::min(first + kRows, list.GetCount()); i++) {
        const Playlist::Entry& entry = list.Get(i);
        const int y = kListTop + (i - first) * kRowHeight;
        if (i == index) {
            Fill(canvas, 4, y - 2, kTouchWidth - 8, kRowHeight, kDark);
        }
        canvas.Text(8, y, Shorten(entry.name, kNameLength), i == index ? kWhite : kGrey);
        const float seconds = static_cast<float>(entry.length) / static_cast<float>(entry.rate);
        canvas.Text(256, y, FormatTime(seconds), kGrey);
        canvas.Text(300, y, entry.loops ? "o" : "", kLit);
    }
    canvas.Text(8, 230, std::to_string(index + 1) + " of " + std::to_string(list.GetCount()) + "    o: it loops",
                kGrey);
}

} // namespace Sounds
