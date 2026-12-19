// Dialog/CrashReport.rsc -- "the last run crashed: send the report?" (NOT RETAIL; authored for this
// port; src/diag/crash_report.h has the design). Not an extension row: the dialog only uses the
// extension resources' build path (this folder, tools/ext_rsc_embed.py).
//
// Shape: a column in the game's dialog frame. The title, what happened, the anonymity line in its
// own frame and the medium font (the UI has no bold or underlined text: a frame, a bigger font and a
// colour set by the controller are its emphasis), the report itself in a scrolling list, and the
// last row: the "Reset settings" check box at the left, the three answers (Never ask, Don't send,
// Send) at the right.
//
// Controller: src/game/Dialog/crashreportdialog.cpp. It looks up, by name: buttonSend,
// buttonDontSend, buttonNever, checkReset, textAnonymous, tableReport; template 0 (reportLine) is
// one line of the report, its text the general table's "Parameter" (@0).
//
// The look comes from the game's own objects taken by reference (SharedElements, Mod), all of them
// objects the packages hold because a game dialog reaches them.

Dialog resource		// Dialog/CrashReport.rsc
{
	Flags _flags = Modal | PauseGame | FirstDraw;
	ElementDescription _rootElement = "dialogRoot";

	ElementDescription _templates [ "reportLine" ]		// GetTemplate(0): one per line of the report
}

StringTable crashReportStrings
{
	Entry _strings
	[
		{ String _name = "Title";			String _text = "Send a crash report?"; }
		{ String _name = "Intro";			String _text = "OpenBA did not close normally last time, you can optionally choose to report this issue."; }
		{ String _name = "Anonymous";		String _text = "The report is anonymous: it holds nothing that identifies you."; }
		{ String _name = "ReportHeading";	String _text = "This is everything that would be sent:"; }
		{ String _name = "Send";			String _text = "Send"; }
		{ String _name = "SendTip";			String _text = "Send the report shown above to the OpenBA developers, once."; }
		{ String _name = "DontSend";		String _text = "Don't send"; }
		{ String _name = "DontSendTip";		String _text = "Delete this report. You are asked again after another crash."; }
		{ String _name = "Never";			String _text = "Never ask"; }
		{ String _name = "NeverTip";		String _text = "Delete this report and never ask again. To undo, remove the CrashReportNever line from settings.cfg."; }
		{ String _name = "Reset";			String _text = "Reset settings to default"; }
		{ String _name = "ResetTip";		String _text = "Put the video, sound and control settings back to their defaults at the next start. Use it when the game crashes every time."; }
	]
}

GroupDescription dialogRoot
{
	Alignment _alignment = MidCenter; ElementDescription _elements [ "SharedElements.rsc:dialogBorder" "dialogBody" ]
}

RibbonDescription dialogBody
{
	bool _vertical = true; int _cellPad = 6;
	int _leftPad = 8; int _rightPad = 8; int _topPad = 8; int _bottomPad = 8;
	ElementDescription _elements [ "labelTitle" "textIntro" "anonymousBox" "textReportHeading" "reportList" "buttonRow" ]
}

LabelDescription labelTitle : "Mod.rsc:labelTitle"
{
	StringTable _stringTable = "CrashReport.rsc:crashReportStrings"; String _text = "Title";
}

TextDescription bodyText
{
	Alignment _alignment = MidLeft;
	Font _font = "Font/FontSmall.rsc";
	StringTable _stringTable = "CrashReport.rsc:crashReportStrings";
	bool _wordWrap = true; int _wordWrapSize = 596;
}

TextDescription textIntro : "bodyText" { String _text = "Intro"; }
TextDescription textReportHeading : "bodyText" { String _text = "ReportHeading"; }

// The anonymity line: framed, in the medium font; the controller colours it.
LayoutDescription anonymousBox
{
	ElementDescription _border = "Mod.rsc:borderLine";
	int _leftPad = 0; int _rightPad = 6; int _topPad = 2; int _bottomPad = 2;

	LayoutItem _elements [
		{
			String _name = "line"; ElementDescription _element = "textAnonymous";
			LayoutHorizontal _xLayout = LeftToLeft; LayoutVertical _yLayout = TopToTop;
		}
	]
}

TextDescription textAnonymous
{
	Alignment _alignment = MidLeft;
	Font _font = "Font/FontMedium.rsc";
	StringTable _stringTable = "CrashReport.rsc:crashReportStrings"; String _text = "Anonymous";
	bool _wordWrap = true; int _wordWrapSize = 580;
}

// The report: the Mods dialog's scrolling list at our size, one text row per line.
ContainerDescription reportList : "Mod.rsc:tableList"
{
	int _width = 596;
	int _height = 240;
	int _scrollSpacing = 4;
	ElementDescription _content = "tableReport";
}

RibbonDescription tableReport : "Mod.rsc:tableMods"
{
}

TextDescription reportLine
{
	Alignment _alignment = MidLeft;
	Font _font = "Font/FontSmall.rsc";
	StringTable _stringTable = "StringTable.rsc:general"; String _text = "Parameter";
	int _leftPad = 4;
	bool _wordWrap = true; int _wordWrapSize = 560;
}

// The last row: the reset check box and its label from the left edge, then the three answers, which
// end at the list's right edge (the group's width is the list's 596 less three buttons).
RibbonDescription buttonRow
{
	Alignment _alignment = MidLeft; int _cellPad = 4;
	ElementDescription _elements [ "resetGroup" "buttonNever" "buttonDontSend" "buttonSend" ]
}

// "Reset settings to default": applied with whichever answer closes the dialog.
RibbonDescription resetGroup
{
	Alignment _alignment = MidLeft; int _cellPad = 6;
	int _minWidth = 304;
	ElementDescription _elements [ "checkReset" "textReset" ]
}

CheckDescription checkReset : "Mod.rsc:checkLoaded"
{
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "CrashReport.rsc:crashReportStrings"; String _toolTipText = "ResetTip";
}

TextDescription textReset : "bodyText"
{
	String _text = "Reset"; bool _wordWrap = false;
}

// A button's caption, centred in it; the three buttons are one width.
TextDescription buttonText : "SharedElements.rsc:buttonApplyText"
{
	Alignment _alignment = MidCenter;
	StringTable _stringTable = "CrashReport.rsc:crashReportStrings";
}

ButtonDescription answerButton : "SharedElements.rsc:buttonApply"
{
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "CrashReport.rsc:crashReportStrings";
	int _minWidth = 92;
}

ButtonDescription buttonSend : "answerButton" { ElementDescription _content = "textSend"; String _toolTipText = "SendTip"; }
TextDescription textSend : "buttonText" { String _text = "Send"; }

ButtonDescription buttonDontSend : "answerButton" { ElementDescription _content = "textDontSend"; String _toolTipText = "DontSendTip"; }
TextDescription textDontSend : "buttonText" { String _text = "DontSend"; }

ButtonDescription buttonNever : "answerButton" { ElementDescription _content = "textNever"; String _toolTipText = "NeverTip"; }
TextDescription textNever : "buttonText" { String _text = "Never"; }
