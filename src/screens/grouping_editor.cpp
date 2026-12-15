/***************************************************************************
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

#include "screens/grouping_editor.h"
#include "screens/playlist.h"
#include "curses/menu_impl.h"
#include "screens/screen_switcher.h"
#include "title.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iostream>
#include "charset.h"
#include "utility/string.h"
#include "display.h"
#include "global.h"
#include "helpers.h"
#include "mpdpp.h"
#include "mutable_song.h"
#include "settings.h"
#include "status.h"
#include "statusbar.h"
#include "tags.h"

using Global::MainHeight;
using Global::MainStartY;

namespace {
const std::string kNewGroupingLabel = "[+ Add Grouping...]";

std::string effectiveArtist(const MPD::Song &s)
{
	std::string aa = s.getAlbumArtist();
	return aa.empty() ? s.getArtist() : aa;
}

std::vector<MPD::Song> searchSongsByEffectiveArtist(const std::string &grp, const std::string &art, const std::string *alb_filter = nullptr)
{
	std::vector<MPD::Song> res;
	// 1. Songs mit gesetztem AlbumArtist == art
	Mpd.StartSearch(true);
	if (!grp.empty())
		Mpd.AddSearch(MPD_TAG_GROUPING, grp);
	Mpd.AddSearch(MPD_TAG_ALBUM_ARTIST, art);
	if (alb_filter != nullptr)
		Mpd.AddSearch(MPD_TAG_ALBUM, *alb_filter);
	for (MPD::SongIterator it = Mpd.CommitSearchSongs(), end; it != end; ++it)
		res.push_back(std::move(*it));

	// 2. Songs ohne AlbumArtist, aber mit Artist == art
	Mpd.StartSearch(true);
	if (!grp.empty())
		Mpd.AddSearch(MPD_TAG_GROUPING, grp);
	Mpd.AddSearch(MPD_TAG_ALBUM_ARTIST, "");
	Mpd.AddSearch(MPD_TAG_ARTIST, art);
	if (alb_filter != nullptr)
		Mpd.AddSearch(MPD_TAG_ALBUM, *alb_filter);
	for (MPD::SongIterator it = Mpd.CommitSearchSongs(), end; it != end; ++it)
		res.push_back(std::move(*it));

	return res;
}

void displayStringItem(NC::Menu<std::string> &menu)
{
	menu << Charset::utf8ToLocale(menu.drawn()->value());
}

void displaySelectableStringItem(NC::Menu<std::string> &menu)
{
	bool sel = menu.drawn()->isSelected();
	if (sel)
		menu << NC::Color::Yellow << NC::Format::Bold << "* ";
	menu << Charset::utf8ToLocale(menu.drawn()->value());
	if (sel)
		menu << NC::Format::NoBold << NC::Color::End;
}

void displaySongItem(NC::Menu<MPD::Song> &menu)
{
	bool sel = menu.drawn()->isSelected();
	const auto &s = menu.drawn()->value();
	std::string track = s.getTrack();
	std::string line = track.empty() ? s.getTitle() : (track + ". " + s.getTitle());
	if (line.empty())
		line = s.getName();
	if (sel)
		menu << NC::Color::Yellow << NC::Format::Bold << "* ";
	menu << Charset::utf8ToLocale(line);
	if (sel)
		menu << NC::Format::NoBold << NC::Color::End;
}
void drawGroupingProgress(size_t current, size_t total, const std::string &msg, short bg_color = COLOR_GREEN)
{
	using Global::wFooter;
	size_t width = wFooter->getWidth();
	size_t y = wFooter->getHeight() > 1 ? 1 : 0;

	std::string line = msg;
	if (line.size() < width)
		line.append(width - line.size(), ' ');
	else if (line.size() > width)
		line.resize(width);

	size_t filled = total > 0 ? (current * width) / total : width;
	if (filled > width)
		filled = width;

	wFooter->goToXY(0, y);
	*wFooter << NC::Color(COLOR_BLACK, bg_color) << Charset::utf8ToLocale(line.substr(0, filled))
	         << NC::Color::End << Charset::utf8ToLocale(line.substr(filled));
	wFooter->refresh();
}
}

GroupingEditor *myGroupingEditor;

GroupingEditor::GroupingEditor()
: m_active_column(0)
, m_reload_pending(true)
, m_waiting_for_mpd_update(false)
, m_last_grp_idx(0)
, m_last_art_idx(0)
, m_last_alb_idx(0)
{
	for (auto **mp : { &m_groupings, &m_artists, &m_albums })
	{
		*mp = new NC::Menu<std::string>(0, MainStartY, 10, MainHeight, "", Config.main_color, NC::Border());
		(*mp)->setHighlighting(true);
		(*mp)->cyclicScrolling(Config.use_cyclic_scrolling);
		(*mp)->centeredCursor(Config.centered_cursor);
		(*mp)->setItemDisplayer(displayStringItem);
	}
	m_artists->setItemDisplayer(displaySelectableStringItem);
	m_albums->setItemDisplayer(displaySelectableStringItem);

	m_tracks = new NC::Menu<MPD::Song>(0, MainStartY, 10, MainHeight, "", Config.main_color, NC::Border());
	m_tracks->setHighlighting(true);
	m_tracks->cyclicScrolling(Config.use_cyclic_scrolling);
	m_tracks->centeredCursor(Config.centered_cursor);
	m_tracks->setItemDisplayer(displaySongItem);

	w = m_groupings;
	resize();
}

void GroupingEditor::switchTo()
{
	SwitchTo::execute(this);
	if (m_reload_pending)
		reloadDatabase();
	drawHeader();
	refresh();
}

void GroupingEditor::resize()
{
	size_t x_offset, width;
	getWindowResizeParams(x_offset, width);

	size_t usable = width > 3 ? width - 3 : width;
	size_t col_w = usable / 4;
	size_t rem = usable % 4;

	size_t w0 = col_w;
	size_t w1 = col_w;
	size_t w2 = col_w;
	size_t w3 = col_w + rem;

	m_groupings->resize(w0, MainHeight);
	m_groupings->moveTo(x_offset, MainStartY);

	m_artists->resize(w1, MainHeight);
	m_artists->moveTo(x_offset + w0 + 1, MainStartY);

	m_albums->resize(w2, MainHeight);
	m_albums->moveTo(x_offset + w0 + w1 + 2, MainStartY);

	m_tracks->resize(w3, MainHeight);
	m_tracks->moveTo(x_offset + w0 + w1 + w2 + 3, MainStartY);

	updateHeaders();
	hasToBeResized = false;
}

std::wstring GroupingEditor::title()
{
	return L"Grouping editor";
}

void GroupingEditor::updateHeaders()
{
	if (!Config.titles_visibility)
		return;
	m_groupings->setTitle(m_active_column == 0 ? "[Groupings]" : "Groupings");
	m_artists->setTitle(m_active_column == 1 ? "[Album Artists]" : "Album Artists");
	m_albums->setTitle(m_active_column == 2 ? "[Albums]" : "Albums");
	m_tracks->setTitle(m_active_column == 3 ? "[Tracks]" : "Tracks");
}

void GroupingEditor::focusColumn(size_t col)
{
	m_active_column = col;
	if (col == 0) w = m_groupings;
	else if (col == 1) w = m_artists;
	else if (col == 2) w = m_albums;
	else w = m_tracks;
	updateHeaders();
}

void GroupingEditor::previousColumn()
{
	if (m_active_column > 0)
		focusColumn(m_active_column - 1);
}

void GroupingEditor::nextColumn()
{
	if (m_active_column < 3)
		focusColumn(m_active_column + 1);
}

void GroupingEditor::refresh()
{
	m_groupings->Window::clear();
	m_groupings->display();
	drawSeparator(m_artists->getStartX() - 1);
	m_artists->Window::clear();
	m_artists->display();
	drawSeparator(m_albums->getStartX() - 1);
	m_albums->Window::clear();
	m_albums->display();
	drawSeparator(m_tracks->getStartX() - 1);
	m_tracks->Window::clear();
	m_tracks->display();
}

void GroupingEditor::update()
{
	if (m_waiting_for_mpd_update)
	{
		if (Mpd.getStatus().updateID() == 0)
		{
			m_waiting_for_mpd_update = false;
			m_reload_pending = true;
			Global::wFooter->clear();
			Status::Changes::playerState();
			Status::Changes::elapsedTime(false);
			Statusbar::print("MPD database update finished.");
		}
		else
		{
			drawGroupingProgress(1, 1, "Waiting for MPD database update...", COLOR_YELLOW);
			return;
		}
	}

	if (m_reload_pending || m_groupings->empty())
	{
		reloadDatabase();
	}
	else if (!m_groupings->empty() && m_groupings->choice() != m_last_grp_idx)
	{
		m_last_grp_idx = m_groupings->choice();
		syncColumns(0);
	}
	else if (!m_artists->empty() && m_artists->choice() != m_last_art_idx)
	{
		m_last_art_idx = m_artists->choice();
		syncColumns(1);
	}
	else if (!m_albums->empty() && m_albums->choice() != m_last_alb_idx)
	{
		m_last_alb_idx = m_albums->choice();
		syncColumns(2);
	}
	refresh();
}

int GroupingEditor::windowTimeout()
{
	return 200;
}

void GroupingEditor::mouseButtonPressed(MEVENT me)
{
	auto checkMenu = [&](auto *menu, size_t col) {
		if (menu->hasCoords(me.x, me.y))
		{
			focusColumn(col);
			if (size_t(me.y) >= menu->getStarty()) { size_t pos = me.y - menu->getStarty(); if (pos < menu->size()) menu->highlight(pos); }
			syncColumns(col);
			return true;
		}
		return false;
	};

	if (checkMenu(m_groupings, 0)) return;
	if (checkMenu(m_artists, 1)) return;
	if (checkMenu(m_albums, 2)) return;
	checkMenu(m_tracks, 3);
}

void GroupingEditor::reloadDatabase()
{
	m_reload_pending = false;

	std::string prev_grp = m_groupings->empty() ? "" : m_groupings->current()->value();

	m_groupings->clear();
	m_groupings->addItem(kNewGroupingLabel);
	if (!m_custom_grouping.empty())
		m_groupings->addItem(m_custom_grouping);

	std::set<std::string> groups;
	try
	{
		MPD::StringIterator it = Mpd.GetList(MPD_TAG_GROUPING), end;
		for (; it != end; ++it)
		{
			if (!it->empty() && *it != m_custom_grouping)
				groups.insert(*it);
		}
	}
	catch (MPD::Error &) { }

	for (const auto &g : groups)
		m_groupings->addItem(g);

	if (!prev_grp.empty())
	{
		for (size_t i = 0; i < m_groupings->size(); ++i)
		{
			if ((*m_groupings)[i].value() == prev_grp)
			{
				m_groupings->highlight(i);
				break;
			}
		}
	}

	m_last_grp_idx = m_groupings->empty() ? 0 : m_groupings->choice();
	syncColumns(0);
}

void GroupingEditor::syncColumns(int fromColumn)
{
	if (fromColumn <= 0)
	{
		m_artists->clear();
		if (!m_groupings->empty())
		{
			const std::string &grp = m_groupings->current()->value();
			std::set<std::string> artists;
			try
			{
				if (grp == kNewGroupingLabel)
				{
					for (MPD::StringIterator it = Mpd.GetList(MPD_TAG_ALBUM_ARTIST), end; it != end; ++it)
						if (!it->empty())
							artists.insert(*it);
					Mpd.StartFieldSearch(MPD_TAG_ARTIST);
					Mpd.AddSearch(MPD_TAG_ALBUM_ARTIST, "");
					for (MPD::StringIterator it = Mpd.CommitSearchTags(MPD_TAG_ARTIST), end; it != end; ++it)
						if (!it->empty())
							artists.insert(*it);
				}
				else
				{
					Mpd.StartSearch(true);
					Mpd.AddSearch(MPD_TAG_GROUPING, grp);
					for (MPD::SongIterator it = Mpd.CommitSearchSongs(), end; it != end; ++it)
					{
						std::string a = effectiveArtist(*it);
						if (!a.empty())
							artists.insert(std::move(a));
					}
				}
			}
			catch (MPD::Error &) { }
			for (const auto &a : artists)
				m_artists->addItem(a);
		}
		m_artists->reset();
		m_last_art_idx = 0;
	}

	if (fromColumn <= 1)
	{
		m_albums->clear();
		if (!m_groupings->empty() && !m_artists->empty())
		{
			const std::string &grp = m_groupings->current()->value();
			const std::string &art = m_artists->current()->value();
			std::set<std::string> albums;
			try
			{
				std::string grp_filter = (grp == kNewGroupingLabel) ? "" : grp;
				for (const auto &s : searchSongsByEffectiveArtist(grp_filter, art))
				{
					std::string alb = s.getAlbum();
					albums.insert(alb.empty() ? "<Unknown Album>" : std::move(alb));
				}
			}
			catch (MPD::Error &) { }
			for (const auto &alb : albums)
				m_albums->addItem(alb);
		}
		m_albums->reset();
		m_last_alb_idx = 0;
	}

	if (fromColumn <= 2)
	{
		m_tracks->clear();
		if (!m_groupings->empty() && !m_artists->empty() && !m_albums->empty())
		{
			const std::string &grp = m_groupings->current()->value();
			const std::string &art = m_artists->current()->value();
			const std::string &alb = m_albums->current()->value();
			try
			{
				std::string grp_filter = (grp == kNewGroupingLabel) ? "" : grp;
				std::string alb_val = (alb == "<Unknown Album>") ? "" : alb;
				for (auto &s : searchSongsByEffectiveArtist(grp_filter, art, &alb_val))
					m_tracks->addItem(std::move(s));
			}
			catch (MPD::Error &) { }
		}
		m_tracks->reset();
	}
	refresh();
}

void GroupingEditor::toggleSelection()
{
	if (m_active_column == 1 && !m_artists->empty())
	{
		size_t cur = m_artists->choice();
		m_artists->at(cur).setSelected(!m_artists->at(cur).isSelected());
		if (cur + 1 < m_artists->size())
			m_artists->highlight(cur + 1);
		refresh();
	}
	else if (m_active_column == 2 && !m_albums->empty())
	{
		size_t cur = m_albums->choice();
		m_albums->at(cur).setSelected(!m_albums->at(cur).isSelected());
		if (cur + 1 < m_albums->size())
			m_albums->highlight(cur + 1);
		refresh();
	}
	else if (m_active_column == 3 && !m_tracks->empty())
	{
		size_t cur = m_tracks->choice();
		m_tracks->at(cur).setSelected(!m_tracks->at(cur).isSelected());
		if (cur + 1 < m_tracks->size())
			m_tracks->highlight(cur + 1);
		refresh();
	}
}

void GroupingEditor::assignGrouping()
{
	if (m_groupings->empty())
		return;

	std::string cur_grp = m_groupings->current()->value();

	if (m_active_column == 0)
	{
		if (cur_grp == kNewGroupingLabel)
		{
			std::string name;
			try
			{
				Statusbar::ScopedLock slock;
				Statusbar::put() << "New grouping name: ";
				name = Charset::localeToUtf8(Global::wFooter->prompt());
			}
			catch (NC::PromptAborted &)
			{
				Statusbar::print("Aborted");
				return;
			}
			if (!name.empty())
			{
				m_custom_grouping = name;
				reloadDatabase();
				for (size_t i = 0; i < m_groupings->size(); ++i)
				{
					if ((*m_groupings)[i].value() == name)
					{
						m_groupings->highlight(i);
						m_last_grp_idx = i;
						syncColumns(0);
						break;
					}
				}
			}
		}
		else
		{
			std::vector<MPD::Song> songs;
			try
			{
				Mpd.StartSearch(true);
				Mpd.AddSearch(MPD_TAG_GROUPING, cur_grp);
				MPD::SongIterator it = Mpd.CommitSearchSongs(), end;
				for (; it != end; ++it)
					songs.push_back(std::move(*it));
				if (!songs.empty())
				{
					Mpd.StartCommandsList();
					for (const auto &song : songs)
						Mpd.AddSong(song);
					Mpd.CommitCommandsList();
					myPlaylist->addActiveGrouping(cur_grp);
				}
			}
			catch (MPD::Error &) { }
			Statusbar::printf("Added %1% songs from '%2%' to playlist", songs.size(), cur_grp);
		}
		return;
	}

	typedef std::vector<MPD::Song> SongVec;
	SongVec targets;
	std::string scope_label;

	if (m_active_column == 1 && !m_artists->empty())
	{
		std::vector<std::string> selected_artists;
		for (size_t i = 0; i < m_artists->size(); ++i)
		{
			if (m_artists->at(i).isSelected())
				selected_artists.push_back(m_artists->at(i).value());
		}
		if (!selected_artists.empty())
		{
			scope_label = std::to_string(selected_artists.size()) + " selected artists";
		}
		else
		{
			const std::string &art = m_artists->current()->value();
			scope_label = "Artist '" + art + "'";
			selected_artists.push_back(art);
		}

		std::string grp_filter = (cur_grp == kNewGroupingLabel) ? "" : cur_grp;
		for (const auto &art : selected_artists)
		{
			auto found = searchSongsByEffectiveArtist(grp_filter, art);
			std::move(found.begin(), found.end(), std::back_inserter(targets));
		}
	}
	else if (m_active_column == 2 && !m_artists->empty() && !m_albums->empty())
	{
		const std::string &art = m_artists->current()->value();
		std::vector<std::string> selected_albums;
		for (size_t i = 0; i < m_albums->size(); ++i)
		{
			if (m_albums->at(i).isSelected())
				selected_albums.push_back(m_albums->at(i).value());
		}
		if (!selected_albums.empty())
		{
			scope_label = std::to_string(selected_albums.size()) + " selected albums";
		}
		else
		{
			const std::string &alb = m_albums->current()->value();
			scope_label = "Album '" + alb + "'";
			selected_albums.push_back(alb);
		}

		std::string grp_filter = (cur_grp == kNewGroupingLabel) ? "" : cur_grp;
		for (const auto &alb : selected_albums)
		{
			std::string alb_val = (alb == "<Unknown Album>") ? "" : alb;
			auto found = searchSongsByEffectiveArtist(grp_filter, art, &alb_val);
			std::move(found.begin(), found.end(), std::back_inserter(targets));
		}
	}
	else if (m_active_column == 3 && !m_tracks->empty())
	{
		for (size_t i = 0; i < m_tracks->size(); ++i)
		{
			if (m_tracks->at(i).isSelected())
				targets.push_back(m_tracks->at(i).value());
		}
		if (!targets.empty())
		{
			scope_label = "selected tracks";
		}
		else
		{
			const auto &s = m_tracks->current()->value();
			scope_label = "Track '" + s.getTitle() + "'";
			targets.push_back(s);
		}
	}

	if (targets.empty())
		return;

	bool is_creating = (cur_grp == kNewGroupingLabel);
	if (!is_creating)
		m_custom_grouping.clear();

	Progressbar::ScopedLock progressbar_lock;
	Statusbar::ScopedLock statusbar_lock;

	if (is_creating)
	{
		std::string new_grp;
		try
		{
			Statusbar::put() << "Set Grouping for " << Charset::utf8ToLocale(scope_label)
			                 << " (" << targets.size() << " tracks): ";
			new_grp = Charset::localeToUtf8(Global::wFooter->prompt(Charset::utf8ToLocale(m_custom_grouping)));
		}
		catch (NC::PromptAborted &)
		{
			Statusbar::print("Aborted");
			return;
		}
		if (new_grp.empty())
			return;

		size_t ok_count = 0;
		size_t current_idx = 0;
		std::vector<std::string> failed_files;
		std::set<std::string> dirs;

		for (const auto &s : targets)
		{
			++current_idx;
			if (current_idx == 1 || current_idx % 5 == 0 || current_idx == targets.size())
			{
				drawGroupingProgress(
					current_idx,
					targets.size(),
					"Writing '" + new_grp + "' (" + std::to_string(current_idx) + "/" + std::to_string(targets.size()) + ")...",
					COLOR_GREEN
				);
			}

			MPD::MutableSong ms(s);
			std::vector<std::string> groups;
			unsigned idx = 0;
			for (std::string g; !(g = s.getGrouping(idx)).empty(); ++idx)
			{
				if (std::find(groups.begin(), groups.end(), g) == groups.end())
					groups.push_back(g);
			}
			if (std::find(groups.begin(), groups.end(), new_grp) == groups.end())
				groups.push_back(new_grp);

			for (unsigned i = 0; i < groups.size(); ++i)
				ms.setGrouping(groups[i], i);
			ms.setGrouping("", groups.size());
			if (Tags::write(ms))
			{
				++ok_count;
				std::string dir = s.getDirectory();
				dirs.insert(dir.empty() ? "/" : dir);
			}
			else
			{
				failed_files.push_back(s.getURI());
				std::cerr << "GroupingEditor: Failed to write tags (file locked?): "
				          << s.getURI() << " (" << strerror(errno) << ")\n";
			}
		}

		if (!dirs.empty())
		{
			std::string shared_dir = *dirs.begin();
			for (const auto &d : dirs)
				shared_dir = getSharedDirectory(shared_dir, d);
			Mpd.UpdateDirectory(shared_dir);
			m_waiting_for_mpd_update = true;
			drawGroupingProgress(1, 1, "Waiting for MPD database update...", COLOR_YELLOW);
		}
		else
		{
			m_reload_pending = true;
		}

		if (!failed_files.empty())
			Statusbar::printf("Warning: Added '%1%' to %2%/%3% files (%4% locked/failed - see error.log)",
			                  new_grp, ok_count, targets.size(), failed_files.size());

		for (size_t i = 0; i < m_artists->size(); ++i)
			m_artists->at(i).setSelected(false);
		for (size_t i = 0; i < m_albums->size(); ++i)
			m_albums->at(i).setSelected(false);
		for (size_t i = 0; i < m_tracks->size(); ++i)
			m_tracks->at(i).setSelected(false);
		focusColumn(0);
		m_custom_grouping = new_grp;
	}
	else
	{
		size_t ok_count = 0;
		size_t current_idx = 0;
		std::vector<std::string> failed_files;
		std::set<std::string> dirs;

		for (const auto &s : targets)
		{
			++current_idx;
			if (current_idx == 1 || current_idx % 5 == 0 || current_idx == targets.size())
			{
				drawGroupingProgress(
					current_idx,
					targets.size(),
					"Removing '" + cur_grp + "' (" + std::to_string(current_idx) + "/" + std::to_string(targets.size()) + ")...",
					COLOR_GREEN
				);
			}

			MPD::MutableSong ms(s);
			std::vector<std::string> groups;
			unsigned idx = 0;
			for (std::string g; !(g = s.getGrouping(idx)).empty(); ++idx)
			{
				if (g != cur_grp && std::find(groups.begin(), groups.end(), g) == groups.end())
					groups.push_back(g);
			}
			for (unsigned i = 0; i < groups.size(); ++i)
				ms.setGrouping(groups[i], i);
			ms.setGrouping("", groups.size());
			if (Tags::write(ms))
			{
				++ok_count;
				std::string dir = s.getDirectory();
				dirs.insert(dir.empty() ? "/" : dir);
			}
			else
			{
				failed_files.push_back(s.getURI());
				std::cerr << "GroupingEditor: Failed to write tags (file locked?): "
				          << s.getURI() << " (" << strerror(errno) << ")\n";
			}
		}

		if (!dirs.empty())
		{
			std::string shared_dir = *dirs.begin();
			for (const auto &d : dirs)
				shared_dir = getSharedDirectory(shared_dir, d);
			Mpd.UpdateDirectory(shared_dir);
			m_waiting_for_mpd_update = true;
			drawGroupingProgress(1, 1, "Waiting for MPD database update...", COLOR_YELLOW);
		}
		else
		{
			m_reload_pending = true;
		}

		if (!failed_files.empty())
			Statusbar::printf("Warning: Removed '%1%' from %2%/%3% files (%4% locked/failed - see error.log)",
			                  cur_grp, ok_count, targets.size(), failed_files.size());

		for (size_t i = 0; i < m_artists->size(); ++i)
			m_artists->at(i).setSelected(false);
		for (size_t i = 0; i < m_albums->size(); ++i)
			m_albums->at(i).setSelected(false);
		for (size_t i = 0; i < m_tracks->size(); ++i)
			m_tracks->at(i).setSelected(false);
		focusColumn(0);
	}
}
