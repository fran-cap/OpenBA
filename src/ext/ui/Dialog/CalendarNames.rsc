// Dialog/CalendarNames.rsc -- ext.calendar_names (NOT RETAIL, docs/extensions/handins/CALENDARNAMES.md): the
// names the status bar and the Event Log show for the twelve months of the year, in four calendars. Entry
// Name<i> is calendar (i / 12 + 1), month (i % 12); month 0 is the start of Early Spring (the game's own
// Dialog/StringTable.rsc:seasons has the same twelve words, northern, "Autumn" and all).
//   Name0..11   seasons (northern): the game's own twelve words
//   Name12..23  months (northern): March first (month 0 = Early Spring)
//   Name24..35  seasons (southern): the same words six months on (Early Autumn first)
//   Name36..47  months (southern): September first
// Every name here is NEW; nothing changes while the row is off (src/ext/calendar_names/calendar_names.h).

StringTable calendarNames
{
	Entry _strings
	[
		{ String _name = "Name0";	String _text = "Early Spring"; }
		{ String _name = "Name1";	String _text = "Spring"; }
		{ String _name = "Name2";	String _text = "Late Spring"; }
		{ String _name = "Name3";	String _text = "Early Summer"; }
		{ String _name = "Name4";	String _text = "Summer"; }
		{ String _name = "Name5";	String _text = "Late Summer"; }
		{ String _name = "Name6";	String _text = "Early Autumn"; }
		{ String _name = "Name7";	String _text = "Autumn"; }
		{ String _name = "Name8";	String _text = "Late Autumn"; }
		{ String _name = "Name9";	String _text = "Early Winter"; }
		{ String _name = "Name10";	String _text = "Winter"; }
		{ String _name = "Name11";	String _text = "Late Winter"; }

		{ String _name = "Name12";	String _text = "March"; }
		{ String _name = "Name13";	String _text = "April"; }
		{ String _name = "Name14";	String _text = "May"; }
		{ String _name = "Name15";	String _text = "June"; }
		{ String _name = "Name16";	String _text = "July"; }
		{ String _name = "Name17";	String _text = "August"; }
		{ String _name = "Name18";	String _text = "September"; }
		{ String _name = "Name19";	String _text = "October"; }
		{ String _name = "Name20";	String _text = "November"; }
		{ String _name = "Name21";	String _text = "December"; }
		{ String _name = "Name22";	String _text = "January"; }
		{ String _name = "Name23";	String _text = "February"; }

		{ String _name = "Name24";	String _text = "Early Autumn"; }
		{ String _name = "Name25";	String _text = "Autumn"; }
		{ String _name = "Name26";	String _text = "Late Autumn"; }
		{ String _name = "Name27";	String _text = "Early Winter"; }
		{ String _name = "Name28";	String _text = "Winter"; }
		{ String _name = "Name29";	String _text = "Late Winter"; }
		{ String _name = "Name30";	String _text = "Early Spring"; }
		{ String _name = "Name31";	String _text = "Spring"; }
		{ String _name = "Name32";	String _text = "Late Spring"; }
		{ String _name = "Name33";	String _text = "Early Summer"; }
		{ String _name = "Name34";	String _text = "Summer"; }
		{ String _name = "Name35";	String _text = "Late Summer"; }

		{ String _name = "Name36";	String _text = "September"; }
		{ String _name = "Name37";	String _text = "October"; }
		{ String _name = "Name38";	String _text = "November"; }
		{ String _name = "Name39";	String _text = "December"; }
		{ String _name = "Name40";	String _text = "January"; }
		{ String _name = "Name41";	String _text = "February"; }
		{ String _name = "Name42";	String _text = "March"; }
		{ String _name = "Name43";	String _text = "April"; }
		{ String _name = "Name44";	String _text = "May"; }
		{ String _name = "Name45";	String _text = "June"; }
		{ String _name = "Name46";	String _text = "July"; }
		{ String _name = "Name47";	String _text = "August"; }
	]
}
