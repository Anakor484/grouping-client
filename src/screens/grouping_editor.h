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

#ifndef NCMPCPP_GROUPING_EDITOR_H
#define NCMPCPP_GROUPING_EDITOR_H

#include <map>
#include <string>
#include <vector>
#include "interfaces.h"
#include "screens/screen.h"
#include "song.h"

struct GroupingEditor: Screen<NC::Window *>, Tabbable, HasColumns
{
	GroupingEditor();

	virtual void switchTo() override;
	virtual void resize() override;

	virtual std::wstring title() override;
	virtual ScreenType type() override { return ScreenType::GroupingEditor; }

	virtual void refresh() override;
	virtual void update() override;

	virtual int windowTimeout() override;
	virtual void mouseButtonPressed(MEVENT me) override;

	virtual bool isLockable() override { return true; }
	virtual bool isMergable() override { return true; }

	virtual bool previousColumnAvailable() override { return m_active_column > 0; }
	virtual void previousColumn() override;

	virtual bool nextColumnAvailable() override { return m_active_column < 3; }
	virtual void nextColumn() override;

	void requestUpdate() { m_reload_pending = true; }
	void reloadDatabase();
	void toggleSelection();
	void assignGrouping();

private:
	void syncColumns(int fromColumn);
	void updateHeaders();
	void focusColumn(size_t col);

	NC::Menu<std::string> *m_groupings;
	NC::Menu<std::string> *m_artists;
	NC::Menu<std::string> *m_albums;
	NC::Menu<MPD::Song> *m_tracks;

	size_t m_active_column;
	bool m_reload_pending;
	bool m_waiting_for_mpd_update;
	std::string m_custom_grouping;

	size_t m_last_grp_idx;
	size_t m_last_art_idx;
	size_t m_last_alb_idx;
};

extern GroupingEditor *myGroupingEditor;

#endif // NCMPCPP_GROUPING_EDITOR_H
