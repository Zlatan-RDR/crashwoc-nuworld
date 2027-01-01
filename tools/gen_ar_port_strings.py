#!/usr/bin/env python3
"""Generate src/port/ar_strings.inc from the Arabic Font3DTab encoding table.

Reads 02_encoding.json and 01_texts.json from /tmp/ar_ref/port_transfer (or --ref),
verifies 100% byte-for-byte parity with the game's reference strings, validates
every glyph against the 191-entry Font3DTab, checks printf format specifiers and
buffer limits, and emits C11-safe escaped byte literals.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

RIGHT = set("اأإآدذرزوؤةى")
DUAL = set("بتثجحخسشصضطظعغفقكلمنهيئ")
NON = set("ء")
AR_LETTERS = RIGHT | DUAL | NON
MARKS = set("ًٍّ")

# Button prompt glyphs in Text3D/font3d.c; never reversed with Arabic.
FORMAT_RE = re.compile(r"%%|%[-+ #0]*\d*(?:\.\d+)?[diuoxXfFeEgGcsp]")
SPECIAL_LTR_TOKENS = re.compile(r"%%|%[-+ #0]*\d*(?:\.\d+)?[diuoxXfFeEgGcsp]")

# All UI strings across src/port/{menu,savemenu,nameentry,text}.c and src/menus/{words.h,rowtext.c}.
# Format: (english_key, arabic_logical, max_bytes_limit)
# Keep nw_help_words short enough to avoid RTL left-to-right wrapping inside the 252-282 px card.
PORT_STRINGS: list[tuple[str, str, int]] = [
    # --- Credits (Section 4) ---
    # Note: Font3DTab has no shadda on د, so "مقدم" is used instead of "مقدّم".
    ("PRESENTED BY MAJD LOCALIZATION", "مقدم من فريق مجد للتعريب", 71),
    ("AR: HISHAM  -  PORT: HAMZA", "تعريب: هشام - نقل البورت: حمزة", 71),

    # --- Platform name for QUIT TO %s ---
    ("ANDROID", "أندرويد", 32),
    ("QUIT TO ANDROID", "إغلاق اللعبة", 64),

    # --- src/port/menu.c ---
    ("MODS (SOON)", "التعديلات (قريباً)", 64),
    ("NEW VERSION AVAILABLE", "يتوفر إصدار جديد", 64),
    ("PRESS u TO UPDATE", "اضغط u للتحديث", 64),
    ("TAP HERE TO UPDATE", "المس هنا للتحديث", 64),
    ("PRESS u TO TRY AGAIN", "اضغط u للمحاولة مجدداً", 64),
    ("TAP HERE TO TRY AGAIN", "المس هنا للمحاولة مجدداً", 64),
    ("DOWNLOADING: %d%%", "جارٍ التنزيل: %d%%", 31),
    ("UPDATE FAILED", "فشل التحديث", 64),
    ("NOT ENOUGH FREE SPACE", "لا توجد مساحة كافية", 64),
    ("AUTOSAVE", "الحفظ التلقائي", 64),
    ("BACK", "رجوع", 64),
    ("PREVIOUS VERSIONS", "الإصدارات السابقة", 64),
    ("ENABLE", "تفعيل", 64),
    ("DISABLE", "تعطيل", 64),
    ("CONTINUE WITHOUT", "المتابعة بدونه", 64),
    ("ENABLE AUTOSAVE?", "تفعيل الحفظ التلقائي؟", 64),
    ("PROGRESS IS SAVED AUTOMATICALLY", "يحفظ التقدم تلقائياً", 64),
    ("IN A SEPARATE SLOT. MANUAL SAVING", "في خانة مستقلة، ويعمل الحفظ", 64),
    ("CAN STILL BE PERFORMED NORMALLY.", "اليدوي بشكل طبيعي.", 64),
    ("AUTOSAVE CAN BE TURNED ON AND OFF", "يمكنك تشغيله أو إيقافه", 64),
    ("AT ANY TIME IN THE OPTIONS MENU.", "من قائمة الخيارات.", 64),
    ("A NEWER AUTOSAVE EXISTS.", "يوجد حفظ تلقائي أحدث.", 64),
    ("REPLACE IT WITH THIS PROGRESS?", "استبداله بهذا التقدم؟", 64),
    ("ITS PREVIOUS VERSIONS WILL BE KEPT.", "ستحفظ إصداراته السابقة.", 64),
    ("OPEN BROWSER?", "فتح المتصفح؟", 64),
    ("THIS OPENS THE RELEASE PAGE", "سيفتح رابط الإصدار", 64),
    ("OF THE NEW VERSION IN YOUR BROWSER.", "الجديد في المتصفح.", 64),
    ("DOWNLOAD AND START THE NEW VERSION.", "نزل الإصدار الجديد وشغله.", 64),
    ("OPEN BROWSER", "فتح المتصفح", 64),
    ("UPDATE NOW?", "التحديث الآن؟", 64),
    ("NUWORLD CLOSES, DOWNLOADS THE NEW", "يغلق البورت وينزل الإصدار", 64),
    ("VERSION AND STARTS AGAIN.", "الجديد ثم يعود للعمل.", 64),
    ("YOUR SAVES AND SETTINGS STAY.", "تبقى بياناتك وإعداداتك.", 64),
    ("UPDATE", "تحديث", 64),
    ("MOVE NUWORLD FIRST", "انقل البورت أولاً", 64),
    ("CLOSE NUWORLD, DRAG IT TO THE", "أغلق البورت وانقله إلى مجلد", 64),
    ("APPLICATIONS FOLDER AND START IT THERE.", "التطبيقات ثم شغله من هناك.", 64),
    ("THEN IT CAN UPDATE ITSELF.", "بعدها يمكنه تحديث نفسه.", 64),
    ("LOAD GAME", "تحميل اللعبة", 64),
    ("PREVIOUS VERSION", "الإصدار السابق", 64),
    ("TWO SAVES AGO", "قبل حفظين", 64),
    ("VERSION NOT AVAILABLE", "الإصدار غير متاح", 64),
    ("AUTOSAVE IN PROGRESS...", "جارٍ الحفظ التلقائي...", 64),
    ("AUTOSAVE COMPLETE", "تم الحفظ التلقائي", 64),
    ("AUTOSAVE FAILED", "فشل الحفظ التلقائي", 64),
    ("SAVE RECOVERED FROM BACKUP", "تم استرداد الحفظ الاحتياطي", 64),
    ("ARE YOU SURE?", "هل أنت متأكد؟", 64),
    ("UNSAVED PROGRESS", "سيفقد التقدم", 64),
    ("WILL BE LOST.", "غير المحفوظ.", 64),
    ("QUIT TO %s", "الخروج إلى %s", 64),
    ("SAVING...", "جارٍ الحفظ...", 64),
    ("DELETING...", "جارٍ الحذف...", 64),

    # --- src/port/savemenu.c ---
    ("PC", "الجهاز", 64),
    ("STEAM DECK", "STEAM DECK", 64),
    ("MANUAL SAVES", "الحفظ اليدوي", 64),
    ("AUTOSAVES", "الحفظ التلقائي", 64),

    # --- src/port/nameentry.c ---
    ("TYPE YOUR NAME", "اكتب اسمك", 47),
    ("ENTER", "ENTER", 47),
    ("BACKSPACE", "BACKSPACE", 47),
    ("DELETE", "حذف", 47),
    ("ESC", "ESC", 47),
    ("OR USE THE CONTROLLER", "أو استخدم يد التحكم", 47),

    # --- src/port/text.c (power-up hints; preserve button codes u/q/o/v) ---
    ("TO SNEAK ALONG SUSPENDED NITRO", "للتسلل فوق صناديق", 64),
    ("CRATES HOLD u WHILE MOVING", "النيترو المعلقة اضغط u", 64),
    ("TO FIRE FRUIT AT A TARGET", "لإطلاق الفاكهة على هدف،", 64),
    ("HOLD q TO RAISE THE GUN, AIM", "اضغط مطولاً q لرفع البازوكا،", 64),
    ("WITH THE DIRECTIONAL BUTTONS,", "صوب بأزرار الاتجاه،", 64),
    ("THEN PRESS o TO FIRE", "ثم اضغط o للإطلاق", 64),
    ("TO RUN FASTER", "للركض بسرعة أكبر،", 64),
    ("HOLD v WHILE RUNNING", "اضغط مطولاً v أثناء الركض", 64),

    # --- src/menus/words.h ---
    ("PAUSED", "إيقاف مؤقت", 71),
    ("OF %d%%", "من %d%%", 31),
    ("CRATE", "الصناديق", 71),
    ("CLEAR", "صافية", 71),
    ("CLEAR_BIND", "مسح", 71),
    ("THIS LEVEL", "هذه المرحلة", 71),
    ("SELECT", "اختيار", 71),
    ("LEAVE THIS LEVEL?", "مغادرة هذه المرحلة؟", 71),
    ("UNSAVED PROGRESS WILL BE LOST.", "سيفقد التقدم غير المحفوظ.", 71),
    ("PAUSED IN", "متوقف في", 71),
    ("CHANGE", "تغيير", 71),
    ("APPLIES AT THE NEXT START.", "يطبق عند البدء القادم.", 71),
    ("NOT AVAILABLE HERE.", "غير متاح هنا.", 71),
    ("A NEWER AUTOSAVE EXISTS. PRESS AGAIN TO REPLACE IT.", "يوجد حفظ أحدث، اضغط للاستبدال.", 71),
    ("D-PAD", "الاتجاهات", 71),
    ("LEFT STICK", "العصا اليسرى", 71),
    ("RIGHT STICK", "العصا اليمنى", 71),
    ("CROSS", "إكس", 71),
    ("CIRCLE", "دائرة", 71),
    ("SQUARE", "مربع", 71),
    ("TRIANGLE", "مثلث", 71),
    ("UP", "أعلى", 71),
    ("DOWN", "أسفل", 71),
    ("LEFT", "يسار", 71),
    ("RIGHT", "يمين", 71),
    ("KEY %d", "مفتاح %d", 63),
    ("BUTTON %d", "زر %d", 63),
    ("RESET TO DEFAULTS", "استعادة الافتراضي", 71),
    ("ONLY THIS TAB IS RESET.", "يعاد هذا التبويب فقط.", 71),
    ("PRESS THE NEW BUTTON.", "اضغط الزر الجديد.", 71),
    ("PRESS THE NEW KEY.", "اضغط المفتاح الجديد.", 71),
    ("ESC OR WAITING CANCELS.", "ESC أو الانتظار يلغي.", 71),
    ("THE MENUS NEED UP, DOWN, CROSS, TRIANGLE, START AND L1 OR R1.", "القوائم تتطلب الاتجاهات و x و t و START.", 71),
    ("NO GAMEPAD CONNECTED.", "لا توجد يد تحكم متصلة.", 71),
    ("LEVEL SELECT", "اختيار المرحلة", 71),
    ("ROOM", "غرفة", 71),
    ("PLAY", "لعب", 71),
    ("ROOM %d - LEVEL %d", "غرفة %d - مرحلة %d", 71),
    ("ROOM %d - BOSS", "غرفة %d - زعيم", 71),
    ("LOCKED", "مغلق", 71),
    ("BEATEN", "مهزوم", 71),
    ("NEW", "جديد", 71),
    ("MISSING", "ناقص", 71),
    ("%d MISSING", "ناقص %d", 63),
    ("STILL NEEDED", "المتبقي", 71),
    ("COMPLETE", "مكتمل", 71),
    ("CRYSTAL", "بلورة", 71),
    ("CRATE GEM", "جوهرة الصناديق", 71),
    ("CLEAR GEM", "الجوهرة الصافية", 71),
    ("RED GEM", "الجوهرة الحمراء", 71),
    ("GREEN GEM", "الجوهرة الخضراء", 71),
    ("BLUE GEM", "الجوهرة الزرقاء", 71),
    ("YELLOW GEM", "الجوهرة الصفراء", 71),
    ("PURPLE GEM", "الجوهرة البنفسجية", 71),
    ("RELIC", "أثر", 71),
    ("NEXT RELIC", "الأثر التالي", 71),
    ("AFTER THE CRYSTAL", "بعد البلورة", 71),
    ("BEAT THIS BOSS", "اهزم هذا الزعيم", 71),
    ("GET %d CRYSTALS", "اجمع %d بلورات", 63),
    ("GET %d RELICS", "اجمع %d آثار", 63),

    # --- src/menus/rowtext.c: tabs ---
    ("VIDEO", "الفيديو", 71),
    ("AUDIO", "الصوت", 71),
    ("CONTROLS", "التحكم", 71),
    ("GAMEPLAY", "اللعب", 71),
    ("EXTRAS", "مزايا", 71),
    ("TIME TRIALS", "الزمن", 71),
    ("SYSTEM", "النظام", 71),

    # --- src/menus/rowtext.c: section headers & row labels ---
    ("DISPLAY", "العرض", 71),
    ("IMAGE", "الصورة", 71),
    ("EFFECTS", "المؤثرات", 71),
    ("VOLUME", "مستوى الصوت", 71),
    ("SUBTITLES", "الترجمة", 71),
    ("GAMEPAD", "يد التحكم", 71),
    ("TOUCH", "اللمس", 71),
    ("BUTTONS", "الأزرار", 71),
    ("CHANGE BUTTONS", "تغيير الأزرار", 71),
    ("MOVEMENT", "الحركة", 71),
    ("HUD", "الواجهة", 71),
    ("CAMERA", "الكاميرا", 71),
    ("HINTS AND FIXES", "التلميحات والإصلاحات", 71),
    ("MINIGAMES", "ألعاب مصغرة", 71),
    ("STORY", "القصة", 71),
    ("FUN", "مرح", 71),
    ("RECORDS", "الأرقام القياسية", 71),
    ("GAME", "اللعبة", 71),
    ("NUWORLD", "البورت", 71),
    ("WINDOW", "النافذة", 71),
    ("RESOLUTION", "الدقة", 71),
    ("VSYNC", "المزامنة الرأسية", 71),
    ("FRAME RATE", "معدل الإطارات", 71),
    ("ASPECT", "نسبة العرض", 71),
    ("GRAPHICS CARD", "بطاقة الرسوميات", 71),
    ("INTERNAL SCALE", "الدقة الداخلية", 71),
    ("MSAA", "تنعيم الحواف", 71),
    ("TEXTURE FILTER", "تنعيم الخامات", 71),
    ("INTERPOLATION", "تنعيم الحركة", 71),
    ("GEMS AND RELICS", "الجواهر والآثار", 71),
    ("DRAW DISTANCE", "مدى الرؤية", 71),
    ("FOG", "الضباب", 71),
    ("DISTANCE BLUR", "ضبابية البعد", 71),
    ("HEAT HAZE", "تموج الحرارة", 71),
    ("MASTER", "العام", 71),
    ("MUSIC", "الموسيقى", 71),
    ("SFX", "المؤثرات الصوتية", 71),
    ("VOICE", "الأصوات", 71),
    ("SUBTITLES ON TITLE SCREEN", "الترجمة بشاشة البداية", 71),
    ("RUMBLE", "الاهتزاز", 71),
    ("LEFT STICK DEADZONE", "نطاق العصا اليسرى", 71),
    ("RIGHT STICK DEADZONE", "نطاق العصا اليمنى", 71),
    ("TRIGGER PRESS POINT", "حساسية الزناد", 71),
    ("BUTTON PROMPTS", "رموز الأزرار", 71),
    ("BUTTON SIZE", "حجم الأزرار", 71),
    ("BUTTON OPACITY", "شفافية الأزرار", 71),
    ("SHOULDER BUTTONS", "أزرار الكتف", 71),
    ("PROFILE", "نمط التحكم", 71),
    ("AIR INDICATOR", "مؤشر الهبوط", 71),
    ("BOSS HEALTH VISUALS", "شريط صحة الزعيم", 71),
    ("CAMERA STABILITY", "ثبات الكاميرا", 71),
    ("VEHICLE CONTROL HINTS", "تلميحات المركبات", 71),
    ("PS2 BUG FIXES", "إصلاح أخطاء PS2", 71),
    ("CRUNCH LOADING MINIGAME", "لعبة كرانش المصغرة", 71),
    ("MINIGAME ON LOADING SCREEN", "لعبة شاشة التحميل", 71),
    ("SHOW BOSS LEVEL PREVIEWS", "معاينة مراحل الزعماء", 71),
    ("SHOW NEW LEVEL PREVIEWS", "معاينة مراحل جديدة", 71),
    ("NEW LASER GATES", "بوابات ليزر جديدة", 71),
    ("PLAY UNUSED AKU AKU CUTSCENE", "مشهد أكو أكو المحذوف", 71),
    ("HOLIDAY CHANGES", "زينة المواسم", 71),
    ("WOMBAT CHEAT", "شفرة WOMBAT", 71),
    ("NAMES OF UP TO 8 LETTERS", "أسماء حتى 8 حروف", 71),
    ("TURNING RELIC ON RECORDS", "دوران الأثر بالأرقام", 71),
    ("PS2 LOAD TIMES", "سرعة تحميل PS2", 71),
    ("DISCORD RICH PRESENCE", "حالة ديسكورد", 71),
    ("CHECK FOR UPDATES", "البحث عن تحديثات", 71),

    # --- src/menus/rowtext.c: value words ---
    ("WINDOWED", "نافذة", 71),
    ("BORDERLESS", "بلا إطار", 71),
    ("FULLSCREEN", "ملء الشاشة", 71),
    ("AUTO", "تلقائي", 71),
    ("ADAPTIVE", "تكيفي", 71),
    ("DISPLAY REFRESH", "تحديث الشاشة", 71),
    ("AT THE EDGES", "عند الحواف", 71),
    ("INSIDE 16:9", "داخل 16:9", 71),
    ("INSIDE 4:3", "داخل 4:3", 71),
    ("RETAIL", "أصلي", 71),
    ("ENHANCED", "محسن", 71),
    ("N. HANCED", "محسن", 71),
    ("BILINEAR", "ثنائي الخط", 71),
    ("KEYBOARD", "لوحة المفاتيح", 71),
    ("CUSTOM", "مخصص", 71),
    ("STICK", "عصا", 71),
    ("HOLD", "ضغط", 71),
    ("TOGGLE", "تبديل", 71),

    # --- src/menus/rowtext.c: concise help descriptions (fit cleanly inside card) ---
    ("BORDERLESS LETS YOU SWITCH TO OTHER WINDOWS.", "يتيح التبديل بين النوافذ.", 71),
    ("BORDERLESS USES THE DESKTOP RESOLUTION.", "يستخدم دقة سطح المكتب.", 71),
    ("WAITS FOR THE SCREEN BEFORE SHOWING A FRAME.", "يمنع تمزق الإطارات.", 71),
    ("FRAMES DRAWN EACH SECOND.", "عدد الإطارات بالثانية.", 71),
    ("AUTO FOLLOWS THE SCREEN. THE PS2 SHOWS 4:3.", "تلقائي أو 4:3 مثل PS2.", 71),
    ("WHERE COUNTERS AND BARS SIT.", "موضع العدادات والأشرطة.", 71),
    ("AUTO ASKS FOR THE FASTER CARD.", "تلقائي يختار الأسرع.", 71),
    ("MULTIPLE OF THE PS2 RESOLUTION.", "مضاعف دقة PS2 الأصلية.", 71),
    ("SMOOTHS THE EDGES OF MODELS.", "ينعم حواف المجسمات.", 71),
    ("RETAIL FILTERS LIKE THE PS2.", "أصلي مطابق لفلترة PS2.", 71),
    ("SMOOTH MOTION AT HIGH FRAME RATES.", "حركة أسلس بمعدل عالي.", 71),
    ("RETAIL SHOWS THEM LIKE THE PS2.", "أصلي يعرضها مثل PS2.", 71),
    ("HOW FAR OBJECTS ARE DRAWN.", "مسافة رسم العناصر.", 71),
    ("HOW STRONG THE FOG OF THE LEVELS IS.", "كثافة الضباب بالمراحل.", 71),
    ("THE PS2 BLURS WHAT THE FOG COVERS.", "تمويه ما خلف الضباب.", 71),
    ("SHIMMER OVER FIRE, WATER AND CANDLES.", "تموج فوق النار والماء.", 71),
    ("VOLUME OF EVERYTHING.", "مستوى الصوت الكلي.", 71),
    ("VOLUME OF THE MUSIC.", "مستوى صوت الموسيقى.", 71),
    ("VOLUME OF THE SOUND EFFECTS.", "مستوى المؤثرات الصوتية.", 71),
    ("VOLUME OF THE VOICES.", "مستوى أصوات الشخصيات.", 71),
    ("FOR SURROUND SPEAKERS.", "لسماعات الصوت المحيطي.", 71),
    ("IN THE LANGUAGE OF THE GAME.", "يعرضها بلغة اللعبة.", 71),
    ("ALSO DURING THE LOGOS AND THE TITLE.", "أيضاً في شاشة البداية.", 71),
    ("0% TURNS IT OFF.", "0% يوقف الاهتزاز.", 71),
    ("HOW FAR THE STICK MOVES BEFORE IT COUNTS.", "حد استجابة العصا.", 71),
    ("HOW FAR A TRIGGER GOES BEFORE IT COUNTS.", "حد استجابة الزناد.", 71),
    ("AUTO FOLLOWS THE DEVICE USED LAST.", "يتبع آخر جهاز مستخدم.", 71),
    ("FOR GAMEPAD AND KEYBOARD.", "لليد ولوحة المفاتيح.", 71),
    ("WHILE PAUSED, THE ARROWS NEXT TO START MOVE THEM.", "تنقل عند الإيقاف المؤقت.", 71),
    ("LOWER SHOWS MORE OF THE GAME.", "الأقل يوضح المشهد أكثر.", 71),
    ("THE STICK STARTS WHERE THE THUMB LANDS.", "العصا تظهر مكان اللمس.", 71),
    ("TOGGLE: ON FOOT, A TAP HOLDS L1, L2 OR R2.", "تبديل يثبت L1 و L2 و R2.", 71),
    ("RETAIL MOVES AS ON THE PS2, N. HANCED IS NUWORLD'S.", "أصلي مثل PS2 أو محسن.", 71),
    ("A RING SHOWS WHERE CRASH LANDS.", "حلقة تحدد مكان الهبوط.", 71),
    ("THE BOSS BAR SPLIT INTO PHASES.", "تقسيم شريط صحة الزعيم.", 71),
    ("HOW MUCH OF A JUMP THE CAMERA IGNORES.", "تجاهل اهتزاز القفز.", 71),
    ("BUTTONS OF A VEHICLE ON ITS FIRST RIDE.", "أزرار المركبة أول مرة.", 71),
    ("FIXES ERRORS OF THE PS2 GAME.", "يصلح أخطاء نسخة PS2.", 71),
    ("CRUNCH WAITS ON THE TOP FLOOR OF THE WARP ROOM.", "كرانش ينتظر بأعلى غرفة الانتقال.", 71),
    ("LOADING THEN TAKES AS LONG AS ON THE PS2.", "يجعل التحميل بسرعة PS2.", 71),
    ("PICTURES OF THE BOSS LEVELS IN THE WARP ROOM.", "صور الزعماء بغرفة الانتقال.", 71),
    ("NEW PICTURES OF THE LEVELS IN THE WARP ROOM.", "صور جديدة بغرفة الانتقال.", 71),
    ("LIGHTNING IN FRONT OF THE LOCKED ROOMS.", "برق أمام الغرف المغلقة.", 71),
    ("PLAYS AFTER THE FIRST BOSS.", "يعرض بعد الزعيم الأول.", 71),
    ("DECORATIONS FOR THE SEASON IN THE WARP ROOM.", "زينة موسمية بغرفة الانتقال.", 71),
    ("A NEW GAME NAMED WOMBAT STARTS WITH EVERYTHING OPEN.", "اسم WOMBAT يفتح كل شيء.", 71),
    ("THE PS2 ALLOWS 3.", "PS2 يسمح فقط ب 3 حروف.", 71),
    ("THE RELIC NEXT TO A NEW RECORD TURNS.", "الأثر يدور عند رقم جديد.", 71),
    ("TEXTS AND VOICES OF THE GAME.", "نصوص وأصوات اللعبة.", 71),
    ("SAVES AFTER EVERY LEVEL.", "يحفظ بعد كل مرحلة.", 71),
    ("LEVELS TAKE AS LONG TO LOAD AS ON THE PS2.", "تحميل المراحل بسرعة PS2.", 71),
    ("SHOWS YOUR LEVEL IN DISCORD.", "يعرض مرحلتك في DISCORD.", 71),
    ("LOOKS FOR A NEWER NUWORLD AT STARTUP.", "يفحص التحديثات عند البدء.", 71),
]


def strip_unsupported_marks(text: str) -> str:
    # Keep ONLY diacritics actually present in 02_encoding.json (handled in encode()).
    # Any unsupported mark causes encode() to fail loudly!
    return text


def positional_forms(text: str) -> list[tuple[str, str]]:
    out: list[tuple[str, str]] = []
    chars = list(text)
    for i, c in enumerate(chars):
        if c not in AR_LETTERS:
            continue
        j = i - 1
        while j >= 0 and chars[j] in MARKS:
            j -= 1
        k = i + 1
        while k < len(chars) and chars[k] in MARKS:
            k += 1
        prev = chars[j] if j >= 0 else ""
        nxt = chars[k] if k < len(chars) else ""
        joins_prev = (c not in NON) and (prev in DUAL)
        joins_next = c in DUAL and nxt in (RIGHT | DUAL)
        pos = (
            "medial" if joins_prev and joins_next else
            "final" if joins_prev else
            "initial" if joins_next else
            "isolated"
        )
        out.append((c, pos))
    return out


def encode_visual(text: str, code: dict[tuple[str, str, str | None], int], valid_bytes: set[int],
                  allow_button_codes: bool = False, allow_exclamation: bool = False) -> bytes:
    """Encode logical Arabic + LTR runs into Font3DTab visual-order single bytes."""
    forms = positional_forms(text)
    form_at: dict[int, tuple[str, str]] = {}
    fi = 0
    for i, c in enumerate(text):
        if c in AR_LETTERS:
            form_at[i] = forms[fi]
            fi += 1

    has_ar = any(ch in AR_LETTERS for ch in text)
    mirror_map = {"(": ")", ")": "(", "[": "]", "]": "[", "<": ">", ">": "<"}
    # Mirror paired brackets only when the enclosed span contains Arabic (preserve LTR "(8MB) (p)").
    rtl_bracket_idx: set[int] = set()
    if has_ar:
        open_to_close = {"(": ")", "[": "]", "<": ">"}
        stack: list[tuple[str, int]] = []
        for idx, ch in enumerate(text):
            if ch in open_to_close:
                stack.append((ch, idx))
            elif ch in open_to_close.values():
                for s_i in range(len(stack) - 1, -1, -1):
                    if open_to_close[stack[s_i][0]] == ch:
                        _, o_idx = stack.pop(s_i)
                        if any(c in AR_LETTERS for c in text[o_idx + 1:idx]):
                            rtl_bracket_idx.add(o_idx)
                            rtl_bracket_idx.add(idx)
                        break

    toks: list[tuple[str, int, bool]] = []
    i = 0
    while i < len(text):
        # Preserve printf specifiers verbatim as LTR units.
        if text[i] == "%":
            m = FORMAT_RE.match(text, i)
            if m:
                for ch in m.group(0):
                    toks.append(("ltr", ord(ch), True))
                i = m.end()
                continue
        c = text[i]
        if i in rtl_bracket_idx:
            toks.append(("ar", ord(mirror_map[c]), False))
            i += 1
        elif c == "ل" and i + 1 < len(text) and text[i + 1] in "اأإآ" and not (i + 2 < len(text) and text[i + 2] in MARKS):
            pos = "final" if form_at[i][1] in ("medial", "final") else "isolated"
            key = ("ل" + text[i + 1], pos, None)
            if key not in code:
                raise ValueError(f"Missing lam-alef glyph {key!r} in Font3DTab for {text!r}")
            toks.append(("ar", code[key], False))
            i += 2
        elif c in AR_LETTERS:
            ch, pos = form_at[i]
            dia: str | None = None
            if i + 1 < len(text) and text[i + 1] in MARKS:
                dia = text[i + 1]
                i += 1
            key = (ch, pos, dia)
            if key not in code:
                raise ValueError(f"Missing Arabic glyph {key!r} in Font3DTab for {text!r}")
            toks.append(("ar", code[key], False))
            i += 1
        elif c == "؟":
            toks.append(("ar", code[("؟", "isolated", None)], False))
            i += 1
        elif c == "،":
            toks.append(("ar", code[("،", "isolated", None)], False))
            i += 1
        elif c == " ":
            toks.append(("sp", 0x20, False))
            i += 1
        elif c == "-" and has_ar and (i == 0 or text[i - 1] == " ") and (i + 1 == len(text) or text[i + 1] == " "):
            toks.append(("ar", ord("-"), False))
            i += 1
        elif c in "\u0640\u064b\u064c\u064d\u064e\u064f\u0650\u0651\u0652":
            raise ValueError(f"Standalone unsupported Arabic mark U+{ord(c):04X} in {text!r}")
        else:
            b = ord(c)
            if b > 0x7F or (b not in valid_bytes and not (allow_button_codes and c in "xostqruv")):
                raise ValueError(f"Character {c!r} (U+{b:04X}) missing from Font3DTab for {text!r}")
            if c == "!" and not allow_exclamation:
                raise ValueError(f"'!' has no glyph in Font3DTab (consumes blank advance): {text!r}")
            if c == "#":
                raise ValueError(f"'#' is reserved for Text3D color tags: {text!r}")
            toks.append(("ltr", b, False))
            i += 1

    # Keep space between two LTR tokens inside the same LTR run (e.g. "(8MB) (p)", "STEAM DECK"),
    # but never merge across an Arabic colon separator (e.g. "جارٍ التنزيل: %d%%").
    for idx in range(1, len(toks) - 1):
        if toks[idx][0] == "sp" and toks[idx - 1][0] == "ltr" and toks[idx + 1][0] == "ltr":
            if not (has_ar and toks[idx - 1][1] == ord(":")):
                toks[idx] = ("ltr", toks[idx][1], False)

    runs: list[list] = []
    for kind, b, is_fmt in toks:
        if runs and runs[-1][0] == kind:
            runs[-1][1].append((b, is_fmt))
        else:
            runs.append([kind, [(b, is_fmt)]])

    out = bytearray()
    for kind, pairs in reversed(runs):
        seq = list(reversed(pairs)) if kind == "ar" else pairs
        for b, is_fmt in seq:
            if not is_fmt and b not in valid_bytes and not (allow_button_codes and b in b"xostqruv"):
                raise ValueError(f"Encoded byte 0x{b:02X} not in Font3DTab for {text!r}")
            out.append(b)
    return bytes(out)


def fmt_specs(s: str) -> list[str]:
    return FORMAT_RE.findall(s)


def c_escape(bs: bytes) -> str:
    # Split hex escapes cleanly so following hex digits are never swallowed by \xNN.
    parts: list[str] = []
    need_split = False
    for b in bs:
        if 0x20 <= b <= 0x7E and b not in (ord("\\"), ord('"')):
            ch = chr(b)
            if need_split and ch in "0123456789abcdefABCDEF":
                parts.append('""')
            parts.append(ch)
            need_split = False
        else:
            parts.append(f"\\x{b:02x}")
            need_split = True
    return '"' + "".join(parts) + '"'


def is_valid_utf8_with_high(bs: bytes) -> bool:
    if not any(b >= 0x80 for b in bs):
        return False
    try:
        bs.decode("utf-8")
        return True
    except UnicodeDecodeError:
        return False


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", type=Path, default=Path("/tmp/ar_ref/port_transfer"))
    ap.add_argument("--out", type=Path, default=Path("src/port/ar_strings.inc"))
    ap.add_argument("--verify-only", action="store_true")
    args = ap.parse_args()

    enc_data = json.loads((args.ref / "02_encoding.json").read_text(encoding="utf-8"))
    entries = enc_data["entries"]
    if len(entries) != 191:
        raise RuntimeError(f"Expected 191 Font3DTab entries, got {len(entries)}")

    code = {
        (e["char"], e["position"], e["diacritic"] or None): e["byte_int"]
        for e in entries
        if e["kind"] == "arabic_form"
    }
    valid_bytes = {e["byte_int"] for e in entries} | {0x20}

    # --- Mandatory verification gate against 01_texts.json ---
    texts = json.loads((args.ref / "01_texts.json").read_text(encoding="utf-8"))["texts"]
    checked = 0
    required_checks = {"لعبة جديدة", "غرفة الانتقال", "تحميل اللعبة"}
    seen_required: set[str] = set()
    for row in texts:
        ar = row["arabic_logical"]
        expected = row["arabic_raw_hex"]
        got = encode_visual(ar, code, valid_bytes, allow_button_codes=True, allow_exclamation=True).hex()
        if got != expected:
            raise RuntimeError(f"REF MISMATCH id={row['id']} {ar!r}: got={got} expected={expected}")
        if ar in required_checks:
            seen_required.add(ar)
        checked += 1
    if seen_required != required_checks:
        raise RuntimeError(f"Missing required reference strings: {required_checks - seen_required}")

    # --- Encode and validate every port UI string ---
    seen_keys: set[str] = set()
    encoded_rows: list[tuple[str, str, bytes]] = []
    utf8_ambiguous: list[tuple[str, str, bytes]] = []
    # Keys whose logical Arabic intentionally preserves Text3D button glyphs (u, q, o, v).
    # Note: plain ASCII lowercase in UI strings like "PRESS u TO UPDATE" also uses 'u'.
    for en, ar, max_len in PORT_STRINGS:
        if en in seen_keys:
            raise RuntimeError(f"Duplicate English key: {en!r}")
        seen_keys.add(en)
        # Disallow unsupported diacritics like shadda on د.
        for bad_ch in ar:
            if bad_ch in ("َ", "ُ", "ِ", "ْ", "ٌ"):
                raise RuntimeError(f"Unsupported diacritic U+{ord(bad_ch):04X} in {en!r}: {ar!r}")
        en_specs = fmt_specs(en)
        ar_specs = fmt_specs(ar)
        if en_specs != ar_specs:
            raise RuntimeError(f"Format specifier mismatch for {en!r}: en={en_specs} ar={ar_specs}")
        bs = encode_visual(ar, code, valid_bytes, allow_button_codes=True)
        if len(bs) > max_len:
            raise RuntimeError(f"Length {len(bs)} > {max_len} for {en!r} ({ar!r})")
        # Check for freak valid-UTF-8 collision (especially after formatting %d/%s).
        sample = bs.replace(b"%d", b"99").replace(b"%s", b"ANDROID").replace(b"%%", b"%")
        if is_valid_utf8_with_high(sample) and not any(b < 0x20 for b in sample):
            utf8_ambiguous.append((en, ar, sample))
        encoded_rows.append((en, ar, bs))

    encoded_rows.sort(key=lambda r: r[0])

    # Build 256-entry bitmap of valid Font3DTab bytes (plus space and NuWorld prompt codes q/r/u/v).
    bitmap = [0] * 32
    for b in valid_bytes | set(b"qruv"):
        bitmap[b >> 3] |= 1 << (b & 7)

    lines = [
        "/* Generated by tools/gen_ar_port_strings.py — do not edit by hand. */",
        "/* Encoding derived from 02_encoding.json (191 Font3DTab entries: 59 orig + 132 Arabic). */",
        "",
        "static const unsigned char nw_ar_valid_bytes[32] = {",
        "    " + ", ".join(f"0x{x:02x}u" for x in bitmap[:16]) + ",",
        "    " + ", ".join(f"0x{x:02x}u" for x in bitmap[16:]) + ",",
        "};",
        "",
        "typedef struct NwArEntry {",
        "    const char *en;",
        "    const char *ar;",
        "} NwArEntry;",
        "",
        "static const NwArEntry nw_ar_strings[] = {",
    ]
    for en, _ar, bs in encoded_rows:
        lines.append(f"    {{ {c_escape(en.encode('ascii'))}, {c_escape(bs)} }},")
    lines += [
        "};",
        "",
    ]

    print(f"Verified {checked}/{len(texts)} reference strings from 01_texts.json (100% match).")
    print(f"Verified required keys: {sorted(seen_required)}")
    print(f"Encoded {len(encoded_rows)} port UI strings (0 missing glyphs, 0 format mismatches).")
    if utf8_ambiguous:
        print(f"WARNING: {len(utf8_ambiguous)} strings look like valid UTF-8 with high bytes:")
        for en, ar, samp in utf8_ambiguous:
            print(f"  {en!r} ({ar!r}): {samp.hex()}")
    else:
        print("UTF-8 ambiguity check: 0 collisions.")

    if not args.verify_only:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text("\n".join(lines), encoding="utf-8")
        print(f"Wrote {args.out} ({len(lines)} lines).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
