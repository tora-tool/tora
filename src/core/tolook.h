// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QString>

/**
 * How TOra looks to a new user, and what a profile that has been in use
 * keeps: the theme (Modern, System or Flow), the short toolbar of tools, the
 * QueryModel panel opening by itself. Kept in QSettings under "Look".
 *
 * A profile that was in use before these came keeps what it had (the system's
 * look, a button for every tool, panels opened by hand) until its user
 * chooses otherwise: settle() writes that down once.
 */
namespace toLook
{
    /** Once, at the start, before anything asks: decides for the keys that
     * are not there yet.
     * @param inUse the profile has a saved main window: it is not a new one
     */
    void settle(bool inUse);

    /** The theme is independent of the layout, editor colors and icon set. */
    enum class Theme { Modern, System, Flow };
    Theme theme();
    void setTheme(Theme choice);
    // chosen for the next start; theme() stays what this run was built with
    void chooseTheme(Theme choice);
    Theme savedTheme();
    // TOra is to start again when it has ended (asked for with a change of theme); an exit that was
    // given up takes the wish back
    void askRestart(bool wanted);
    void restartIfAsked();

    bool modern();
    void setModern(bool on);

    /** Light or dark, for the whole application whatever the theme: the
     * system's, or TOra's own Light or Dark. Flow starts with Dark. */
    enum class Appearance { System, Light, Dark };
    Appearance appearance();
    void setAppearance(Appearance choice);

    /** The toolbar of tools is the short one */
    bool compactTools();
    void setCompactTools(bool on);

    /** The QueryModel panel opens when the query at the cursor joins tables */
    bool queryModelOpens();
    void setQueryModelOpens(bool on);

    /** The name of the style the Modern theme asks for on this system, if
     * it asks for one ("windows11" on Windows); else empty */
    QString modernStyle();

    /** The style sheet of the theme in effect for this system: empty for
     * the system's look, and where the Modern theme is a style alone */
    QString styleSheet();

    /** The style sheet of the Modern theme, whatever is in effect (tests) */
    QString modernStyleSheet();

    /** Puts the theme in effect on the application: style sheet and all */
    void apply();
}
