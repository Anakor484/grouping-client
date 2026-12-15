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

	void reloadDatabase();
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
	std::string m_custom_grouping;

	size_t m_last_grp_idx;
	size_t m_last_art_idx;
	size_t m_last_alb_idx;

	// grouping -> artist -> album -> songs
	std::map<std::string, std::map<std::string, std::map<std::string, std::vector<MPD::Song>>>> m_tree;
};

extern GroupingEditor *myGroupingEditor;

#endif // NCMPCPP_GROUPING_EDITOR_H
