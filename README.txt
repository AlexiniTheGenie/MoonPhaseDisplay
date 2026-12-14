Moon display v3.3 = v3.2 (automatic location) + compile fix + everything in English
(replaces all earlier versions: copy all 10 files over your CODE_MoonPase sketch folder.
 LocationCompat.h is NEW. credentials.h and the textures are NOT touched.)

WHAT CHANGED
1. FIX: v3.2 stopped compiling in the Arduino IDE ("'c' was not declared in this scope" in
   LocationAuto.ino). The IDE cannot handle C++ templates inside .ino files, so that helper now
   lives in LocationCompat.h. Nothing else about how it works changed.
2. ALL GERMAN IS NOW ENGLISH: code comments, serial-monitor messages and help text, the moon phase
   names (New Moon, Waxing Crescent, First Quarter, Waxing Gibbous, Full Moon, Waning Gibbous, Last
   Quarter, Waning Crescent) and a few German-derived names (RaDek->RaDec, azimut->azimuth,
   axle->axis, zeitInfo->timeInfo).
   The astronomy was checked to give IDENTICAL numbers before and after (200 test moments).
   Command names and formats are unchanged (e.g. set_time still takes DD.MM.YYYY HH:MM:SS).
3. credentials.h was not replaced (it holds your Wi-Fi). Its two comment lines are still German;
   change them to:
     // Wi-Fi credentials - enter up to 3 networks.
     // Empty SSIDs are ignored.

ARDUINO IDE SETTINGS: ESP32S3 Dev Module, 16MB flash, "16M Flash (3MB APP/9.9MB FATFS)",
OPI PSRAM, USB CDC On Boot enabled, ESP32 core 3.x.

(everything else - automatic location, Wi-Fi setup, the ACU steps, gift prep - is unchanged
 from the v3.2 README)
