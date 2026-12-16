/***************************************************************************
 *   Copyright (C) 2008-2021 by Andrzej Rybczak                            *
 *   andrzej@rybczak.net                                                   *
 *   Copyright (C) 2026 by Frank Ambacher                                  *
 *   anakor@gmx.net                                                        *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA.              *
 ***************************************************************************/

#include <algorithm>
#include <cstring>

#include "display.h"
#include "global.h"
#include "helpers.h"
#include "screens/song_info.h"
#include "screens/tag_editor.h"
#include "tags.h"
#include "title.h"
#include "screens/screen_switcher.h"

#ifdef HAVE_TAGLIB_H
# include "fileref.h"
# include "tag.h"
# include "tpropertymap.h"
# include <boost/lexical_cast.hpp>
#endif // HAVE_TAGLIB_H

using Global::MainHeight;
using Global::MainStartY;

SongInfo *mySongInfo;

namespace {

int parseValidInt(const std::string &str, int min_val, int max_val)
{
	if (str.empty())
		return 0;
	try
	{
		size_t pos = 0;
		int val = std::stoi(str, &pos);
		if (pos != str.size())
			return 0;
		if (val >= min_val && val <= max_val)
			return val;
	}
	catch (...)
	{
	}
	return 0;
}

std::string buildStars(int rating)
{
	int clamped = std::clamp(rating, 0, 10);
	int full = clamped / 2;
	int half = clamped % 2;
	int empty = 5 - full - half;

	std::string stars;
	for (int i = 0; i < full; ++i)
		stars += "\u2605";
	if (half)
		stars += "\u00bd";
	for (int i = 0; i < empty; ++i)
		stars += "\u2606";
	return stars;
}

}

const SongInfo::Metadata SongInfo::Tags[] =
{
	{ "Title",        &MPD::Song::getTitle,       &MPD::MutableSong::setTitle       },
	{ "Artist",       &MPD::Song::getArtist,      &MPD::MutableSong::setArtist      },
	{ "Album Artist", &MPD::Song::getAlbumArtist, &MPD::MutableSong::setAlbumArtist },
	{ "Album",        &MPD::Song::getAlbum,       &MPD::MutableSong::setAlbum       },
	{ "Date",         &MPD::Song::getDate,        &MPD::MutableSong::setDate        },
	{ "Track",        &MPD::Song::getTrack,       &MPD::MutableSong::setTrack       },
	{ "Genre",        &MPD::Song::getGenre,       &MPD::MutableSong::setGenre       },
	{ "Composer",     &MPD::Song::getComposer,    &MPD::MutableSong::setComposer    },
	{ "Grouping",     &MPD::Song::getGrouping,    &MPD::MutableSong::setGrouping    },
	{ "Performer",    &MPD::Song::getPerformer,   &MPD::MutableSong::setPerformer   },
	{ "Disc",         &MPD::Song::getDisc,        &MPD::MutableSong::setDisc        },
	{ "Comment",      &MPD::Song::getComment,     &MPD::MutableSong::setComment     },
	{ 0,              0,                          0                                 }
};

SongInfo::SongInfo()
: Screen(NC::Menu<NC::Buffer>(0, MainStartY, COLS, MainHeight, "", Config.main_color, NC::Border()))
{
	w.cyclicScrolling(Config.use_cyclic_scrolling);
	w.centeredCursor(Config.centered_cursor);
	w.setHighlightPrefix(Config.current_item_prefix);
	w.setHighlightSuffix(Config.current_item_suffix);
	w.setItemDisplayer([](NC::Menu<NC::Buffer> &menu) {
		menu << menu.drawn()->value();
	});
}

void SongInfo::resize()
{
	size_t x_offset, width;
	getWindowResizeParams(x_offset, width);
	w.resize(width, MainHeight);
	w.moveTo(x_offset, MainStartY);
	hasToBeResized = 0;
}

std::wstring SongInfo::title()
{
	return L"Song info";
}

void SongInfo::switchTo()
{
	using Global::myScreen;
	if (myScreen != this)
	{
		auto s = currentSong(myScreen);
		if (!s)
			return;
		SwitchTo::execute(this);
		w.clear();
		w.reset();
		m_song = *s;
		m_rating = 0;
		m_rating_row = std::string::npos;
		PrepareSong(m_song);
		w.refresh();
		drawHeader();
	}
	else
		switchToPreviousScreen();
}

NC::Buffer SongInfo::formatRatingLine(int rating) const
{
	NC::Buffer buf;
	buf << NC::Format::Bold
	    << Config.color1
	    << "Rating    :"
	    << NC::FormattedColor::End<>(Config.color1)
	    << NC::Format::NoBold
	    << " "
	    << Config.color2
	    << buildStars(rating)
	    << NC::FormattedColor::End<>(Config.color2);
	return buf;
}

bool SongInfo::isRatingSelected() const
{
	return !w.empty()
	    && m_rating_row != std::string::npos
	    && w.choice() == m_rating_row;
}

bool SongInfo::changeRating(int delta)
{
	if (!isRatingSelected() || !m_song.isFromDatabase())
		return false;

	int next_rating = std::clamp(m_rating + delta, 0, 10);
	if (next_rating == m_rating)
		return true;

	m_rating = next_rating;
	Mpd.setSticker("song", m_song.getURI(), "rating", std::to_string(m_rating));

	updateRatingRow();
	return true;
}

void SongInfo::updateRatingRow()
{
	if (m_rating_row != std::string::npos && m_rating_row < w.size())
	{
		w[m_rating_row].value() = formatRatingLine(m_rating);
		w.refresh();
	}
}

void SongInfo::PrepareSong(const MPD::Song &s)
{
	auto add_key_value = [this](const char *key, const auto &value) -> size_t {
		NC::Buffer buf;
		buf << NC::Format::Bold
		    << Config.color1
		    << key
		    << ":"
		    << NC::FormattedColor::End<>(Config.color1)
		    << NC::Format::NoBold
		    << " "
		    << Config.color2
		    << value
		    << NC::FormattedColor::End<>(Config.color2);
		w.addItem(std::move(buf));
		return w.size() - 1;
	};

	auto add_separator = [this]() {
		w.addItem(NC::Buffer(), NC::List::Properties::Inactive);
	};

	add_key_value("Filename", s.getName());
	add_key_value("Directory", ShowTag(s.getDirectory()));
	add_key_value("Length", s.getLength());

	int tag_rating = 0;
	std::string db_flags;

# ifdef HAVE_TAGLIB_H
	if (!Config.mpd_music_dir.empty() && !s.isStream())
	{
		std::string path_to_file;
		if (s.isFromDatabase())
			path_to_file += Config.mpd_music_dir;
		path_to_file += s.getURI();
		TagLib::FileRef f(path_to_file.c_str());
		if (!f.isNull())
		{
			add_key_value(
				"Bitrate",
				boost::lexical_cast<std::string>(f.audioProperties()->bitrate()) + " kbps");
			add_key_value(
				"Sample rate",
				boost::lexical_cast<std::string>(f.audioProperties()->sampleRate()) + " Hz");
			add_key_value("Channels", channelsToString(f.audioProperties()->channels()));

			if (f.file())
			{
				const auto &props = f.file()->properties();
				if (props.contains("RATING") && !props["RATING"].isEmpty())
				{
					int raw_tag = parseValidInt(props["RATING"].front().to8Bit(true), 1, 5);
					if (raw_tag > 0)
						tag_rating = raw_tag * 2;
				}
				if (props.contains("DBFLAGS") && !props["DBFLAGS"].isEmpty())
				{
					db_flags = props["DBFLAGS"].front().to8Bit(true);
				}
			}

			auto rginfo = Tags::readReplayGain(f.file());
			if (!rginfo.empty())
			{
				add_separator();
				{
					NC::Buffer buf;
					buf << NC::Format::Bold << Config.color1 << "Reference loudness:"
					    << NC::FormattedColor::End<>(Config.color1) << NC::Format::NoBold
					    << " " << Config.color2 << rginfo.referenceLoudness()
					    << NC::FormattedColor::End<>(Config.color2);
					w.addItem(std::move(buf), NC::List::Properties::Inactive);
				}
				add_key_value("Track gain", rginfo.trackGain());
				add_key_value("Track peak", rginfo.trackPeak());
				add_key_value("Album gain", rginfo.albumGain());
				add_key_value("Album peak", rginfo.albumPeak());
			}
		}
	}
# endif // HAVE_TAGLIB_H
	if (s.isFromDatabase())
	{
		std::string play_count = Mpd.getSticker("song", s.getURI(), "play_count");
		if (play_count.empty())
			play_count = "0";
		add_key_value("Play count", play_count);

		std::string sticker_rating = Mpd.getSticker("song", s.getURI(), "rating");
		if (sticker_rating == "0")
		{
			m_rating = 0;
		}
		else
		{
			int valid_sticker = parseValidInt(sticker_rating, 1, 10);
			if (valid_sticker > 0)
			{
				m_rating = valid_sticker;
			}
			else
			{
				m_rating = tag_rating;
				if (tag_rating > 0)
					Mpd.setSticker("song", s.getURI(), "rating", std::to_string(tag_rating));
			}
		}

		w.addItem(formatRatingLine(m_rating));
		m_rating_row = w.size() - 1;
	}

	add_separator();
	for (const Metadata *m = Tags; m->Name; ++m)
	{
		std::string val = s.getTags(m->Get);
		if (std::strcmp(m->Name, "Comment") == 0 && val.empty())
			continue;

		NC::Buffer buf;
		buf << NC::Format::Bold << m->Name << ":" << NC::Format::NoBold << " ";
		ShowTag(buf, val);
		w.addItem(std::move(buf));

		if (std::strcmp(m->Name, "Grouping") == 0 && !db_flags.empty())
		{
			NC::Buffer flags_buf;
			flags_buf << NC::Format::Bold << "DBFlags:" << NC::Format::NoBold << " ";
			ShowTag(flags_buf, db_flags);
			w.addItem(std::move(flags_buf));
		}
	}
}
