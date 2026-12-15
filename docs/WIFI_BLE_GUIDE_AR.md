# دليل قوائم WiFi و Bluetooth (BLE) — Eye of Ra (`CYD-2432S028`)

> **تنبيه مهم للمعرض (Authorized Lab Use Only):**
> الدليل ده بيشرح كل الأوبشنز الموجودة في قايمة **WiFi** وقايمة **Bluetooth (BLE)** على بوردة `CYD-2432S028`. أي أوبشن فيه Attack / Deauth / Spam / Evil Portal / NetCut يتجرب **فقط** على أجهزتك وشبكة الـ Lab بتاعتك، ومتجرّبوش أبداً على شبكات أو موبايلات ناس تانية.

---

## أولاً: قايمة `WiFi` (كل أوبشن واللي جواه)

أول ما تفتح **WiFi** من الـ Main Menu هتلاقي الاختيارات دي بالترتيب:

### 1. `3-CYD Crypto Link` *(المشروع الأساسي بتاع المعرض — Eye of Ra)*
ده قلب مشروع الـ 3 CYDs بتاعنا، بيشتغل على بروتوكول **ESP-NOW** بفريمات مخصوصة Magic `0x5241` وتشفير `AES-256-GCM`، وجواه:
- **`Transceiver (TX + RX)`**:
  - بيحوّل الـ CYD لـ **Sender و Receiver في نفس الوقت** (يبعت ويستقبل رسايل عبر ESP-NOW).
  - جواه أزرار Touch:
    - **`PLAIN` / `WEAK-XOR` / `AES-GCM`**: يبدّل نوع التشفير (نص مفتوح / XOR ضعيف / تشفير AES-256-GCM قوي).
    - **`SELF+OTA` / `OTA ONLY`**: في `SELF+OTA` تقدر تختبر الإرسال والاستقبال على بوردة واحدة (Loopback) + تبعت في الهوا، وفي `OTA ONLY` بيستقبل بس من البوردات التانية (CYD #1 ⇄ CYD #2).
    - **`KEY:ON` / `KEY:OFF`**: يقفل أو يفتح فك التشفير لايف على آخر رسالة متخزنة.
    - **`TAMP` (Tamper)**: يغيّر 1-bit في الرسالة عشان يورّي الزوار إن `AES-256-GCM` بيكشف التلاعب فوراً (`TAG INVALID`).
    - **`MSG` / `SEND`**: تكتب رسالة جديدة بالكيبورد وتبعتها.
- **`CYD #3: Passive Sniffer`**:
  - ده دور الـ **CYD التالت** (المتنصّت السلبي — 0 TX، مبيبعتش أي حاجة في الهوا).
  - بيلقط بس فريمات المعمل بتاعتنا (`0x5241`) ويرمي باقي ترافيك القاعة (بيعدّهم في `IGN`).
  - جواه أزرار:
    - **`KEY:OFF` / `KEY:ON`**: وهو `OFF` يورّي إن الداتا المشفرة بـ `AES-GCM` مقفولة (`LOCKED`) وباين منها Hex بس؛ أول ما تدوس `KEY:ON` بيفك تشفيرها لايف ويسجلها على الـ microSD في `/EyeOfRa/captures/`.
    - **`CH 6` / `1` / `11`**: يغيّر قناة الاستماع.
    - **`TAMPER`**: يجرّب يغيّر 1-bit في الباكيت الملقط عشان يثبت إن الـ GCM Tag بيرفضه.
    - **`PSK`**: يغيّر كلمة السر المشتركة (Lab Passphrase).
- **`Lab Channel: CH 6`** *(يبدّل بين `CH 6` → `CH 1` → `CH 11`)*: يحدد القناة اللي الـ 3 بوردات هيشتغلوا عليها.
- **`Crypto Self-Test`**: اختبار ذاتي سريع بيتأكد إن `SHA-256` و `PLAIN` و `WEAK_XOR` و `AES-256-GCM` و `Key-OFF Lockout` و `1-Bit Tamper` وفلتر `0x5241` كلهم شغالين `OK`.
- **`Set Lab Passphrase`**: تغيّر الـ Passphrase اللي بيتولد منها مفتاح التشفير (`SHA-256`)، الافتراضي: `EYE-OF-RA-AXIS-LAB-2026`.
- **`Back`**: رجوع لقايمة WiFi.

---

### 2. `Wi-Fi Survey (Lab)` *(مسح سلبي آمن — 0 TX)*
- بيعمل **Passive Scan** (استماع بس للـ Beacons من غير ما يبعت Probe Requests) عشان يشوف شبكات الـ Wi-Fi اللي حواليك ومرتبهم من أقوى إشارة (`RSSI`) للأضعف.
- اللي جواه بعد ما يخلص المسح:
  - **`Export Survey to SD (N)`**: يحفظ تقرير الشبكات كملف JSON على الـ microSD في `/EyeOfRa/reports/`.
  - **قائمة الشبكات (APs)**: لو دوست على أي شبكة يعرضلك تفاصيلها (`SSID`, `BSSID/MAC`, `Channel`, `RSSI`, `Security`).

---

### 3. `Connect to Wifi` *(تظهر لو الـ CYD مش متصل بشبكة)*
- بيعمل Scan للشبكات اللي حواليك وتختار شبكة تتصل بيها كـ **Wi-Fi Client (STA)** (وتكتب الباسورد بالكيبورد وبيتحفظ في الكونفيج).
- اللي جواه:
  - قائمة الشبكات المتاحة (إشارة، نوع التشفير، القناة).
  - **`Hidden SSID`**: لو عايز تتصل بشبكة مخفية وتكتب اسمها بنفسك.
  - **`Main Menu`**: رجوع.

---

### 4. `Start WiFi AP` *(تظهر لو الـ CYD مش متصل بشبكة)*
- بيحوّل الـ CYD نفسه لـ **Access Point (Hotspot)** عشان اللابتوب أو الموبايل يتصل بيه (مثلاً عشان تفتح الـ WebUI).
- بعد ما يشتغل بيعرضلك باسورد الـ AP (الافتراضي: SSID `EyeOfRaLab` / Password `eyeofralab`).

---

### 5. `Turn Off WiFi` *(تظهر بس لو الـ Wi-Fi شغال)*
- بيقفل الـ Wi-Fi تماماً (`WIFI_OFF` + `esp_wifi_deinit`) ويفضي حوالي 45 KB من الـ RAM عشان الـ Bluetooth أو أي موديول تاني يشتغل براحته.

---

### 6. `AP info` *(تظهر بس لو أنت متصل حالياً بشبكة Wi-Fi)*
- يعرضلك معلومات الشبكة اللي أنت متصل بيها دلوقتي: الـ SSID، الـ IP بتاع الـ CYD، الـ Gateway، الـ Subnet، الـ MAC، وقوة الإشارة RSSI.

---

### 7. `Wifi Atks` *(هجمات الـ Wi-Fi — للتجربة في الـ Lab بس)*
لما تدخلها هتلاقي جواها 5 أدوات:
1. **`Target Atks`**: بيعمل Scan للشبكات وتختار شبكة واحدة (Target) وتطبق عليها واحد من دول:
   - **`Information`**: يعرض اسم الشبكة، الـ MAC، والقناة.
   - **`Deauth`**: يبعت فريمات فصل (`Deauthentication`) للعملاء المتصلين بالشبكة المستهدفة.
   - **`Capture Handshake`**: يستنى أو يفصل عميل عشان يلقط الـ **WPA/WPA2 4-Way Handshake** (`EAPOL MSG 1..4`) ويحفظه كملف `.pcap`.
   - **`Clone Portal`**: يعمل شبكة شبه الشبكة المستهدفة ويفتح عليها صفحة Captive Portal.
   - **`Deauth+Clone`**: يفصل الناس من الشبكة الأصلية وفي نفس الوقت يعمل الشبكة المزيفة (Evil Twin).
   - **`Deauth+Clone+Verify`**: نفس اللي فوق بس بيتأكد كمان إن الباسورد اللي اتكتب في الـ Portal هو فعلاً الباسورد الصح بتاع الشبكة الأصلية.
2. **`Karma Attack`**: بيتنصّت على الـ Probe Requests اللي الموبايلات بتدور بيها على شبكات محفوظة، ويعمل APs بنفس الأسماء دي أوتوماتيك عشان الأجهزة تتصل بيه.
3. **`Beacon SPAM`**: يبعت عشرات أسماء شبكات Wi-Fi وهمية في الهوا عشان تبان في قايمة الـ Wi-Fi على الموبايلات، وجواه:
   - **`Funny SSID`**: قائمة أسماء شبكات مضحكة جاهزة.
   - **`Ricky Roll`**: أسماء شبكات بكلمات أغنية Rickroll بالترتيب.
   - **`Random SSID`**: أسماء عشوائية بتتغير كل شوية.
   - **`Single SSID`**: تكتب اسم أساسي وهو يكرره بأرقام (`Name1`, `Name2`...).
   - **`Custom SSIDs`**: تقرأ قائمة أسماء شبكات من ملف `.txt` على الـ SD Card أو LittleFS.
4. **`Deauth Flood`**: يلف على كل الشبكات اللي لقطها ويبعتلها Deauth frames باستمرار *(استخدام في Lab معزول فقط)*.
5. **`Enhanced Deauth`**: خيارات Deauth متقدمة:
   - **`Station Deauth (Single)`**: تفصل جهاز واحد معين بس مش الشبكة كلها.
   - **`Deauth All Clients`**: تفصل كل الأجهزة على الشبكة.
   - **`Deauth Target List`**: تفصل قائمة أهداف محددة.

---

### 8. `Evil Portal` *(بوابة Captive Portal تعليمية)*
- بيعمل شبكة Wi-Fi مفتوحة، وأول ما أي موبايل يتصل بيها بتطلعله صفحة تسجيل دخول (Captive Portal)، وأي بيانات بتتكتب بتتسجل عشان تشرح فكرة الـ Phishing / Captive Portal awareness.
- خطواته اللي بتظهرلك بالترتيب:
  1. اختيار شكل الصفحة: **`Default`** (صفحة جاهزة) أو **`Custom Html`** (صفحة HTML من على الـ SD/LittleFS).
  2. اختيار اسم الشبكة (SSID): تكتبه بالكيبورد أو تختاره من القائمة المحفوظة في Config.
  3. اختيار الـ Gateway IP: **`Default`** أو **`172.0.0.1`** أو **`192.168.4.1`**.

---

### 9. `NetCut` *(فصل أجهزة على نفس الشبكة المحلية بـ ARP Spoofing)*
- لازم تكون متصل بشبكة Wi-Fi الأول (لو مش متصل هيفتحلك `Connect to Wifi` أوتوماتيك).
- بيعمل ARP Scan ويجيبلك كل الأجهزة المتصلة على نفس الراوتر، ولما تختار أي جهاز تقدر تعمل:
  - **`>> Cut Device <<` / `>> Resume <<`**: تقطع النت عن الجهاز ده أو ترجّعه تاني.
  - **`Troll Mode`**: تقطع النت عنه وترجّعه على فترات (تضايقه ببطء/تقطيع متعمد).
  - **`Toggle VIP`**: تحطه في قائمة الـ VIP عشان ميتأثرش بـ `Cut All`.
  - **`Info`**: يعرض الـ IP والـ MAC وحالته.
- وتحت قائمة الأجهزة في أوبشنز عامة: **`Cut All`** (قطع الكل عدا الـ VIP)، **`Troll All`**، **`Resume All`** (إرجاع النت للكل)، **`Troll Timing`** (ضبط أوقات التقطيع)، و **`Re-Scan`**.

---

### 10. `Sniffer` *(PCAP Wi-Fi Sniffer)*
- بيفتح وضع الـ Promiscuous Mode على كل القنوات ويلقط فريمات الـ Wi-Fi ويحفظها كملفات `.pcap` (تتفتح بـ Wireshark) على الـ SD Card (ولو مفيش SD يحفظ على LittleFS).
- وأنت جوه الـ Sniffer لما تدوس `SEL` بتطلعلك قايمة التحكم:
  - **`Capture Mode`**:
    - **`Full Sniff`**: يلقط كل الباكيتات (بيحتاج SD Card).
    - **`Only EAPOL/HS`**: يلقط بس فريمات الـ Handshake (EAPOL).
    - **`Sniff Deauth`**: يلقط فريمات الـ Deauth بس (تكتشف بيها لو حد بيعمل Attack).
  - **`Enable/Disable deauth attack`**: يشغل/يقفل إرسال Deauth كل 15 ثانية عشان يسرّع لقط الـ Handshake.
  - **`Deauth Now`**: يبعت Deauth فوراً.
  - **`Reset Counters`**: يصفّر عدادات الباكيتات والـ Beacons والـ Handshakes.
  - **`Exit Sniffer`**: يقفل الـ Sniffer ويرجع.

---

### 11. `Channel Analyzer` *(محلّل القنوات — Spectrum Plot)*
- بيرسم رسم بياني لايف + Waterfall لمدى الزحمة والاستخدام (`%`) وقوة الإشارة (`dBm`) على كل قنوات الـ 2.4 GHz (من القناة 1 لـ 11).
- ممتاز جداً في المعرض عشان تشوف أنهي قناة فاضية (مثلاً CH 1 أو 6 أو 11) قبل ما تشغّل الـ `3-CYD Crypto Link`!
- تقدر تغيّر سرعة المسح (`dwell ms`) بـ `PREV` / `NEXT` وتخرج بـ `ESC`.

---

### 12. `Jam Detect` *(كاشف التشويش وهجمات الـ Deauth)*
- بيراقب قنوات الـ 2.4 GHz ويعد كام فريم `Deauth` / `Disassoc` بيتبعت في الثانية على كل قناة.
- لو لقى معدل الـ Deauth زاد عن الحد (`threshold`, الافتراضي `10/s`) بيديلك تنبيه أحمر على القناة اللي فيها هجوم.

---

### 13. `Scan Hosts` *(فحص الأجهزة على الشبكة — ARP Scanner)*
- يتصل بالـ Wi-Fi (لو مش متصل) ويعمل ARP Scan على الـ Subnet اللي أنت عليها ويعرضلك كل الأجهزة (IPs / MACs) اللي على نفس الشبكة وتقدر تعمل عليها Ping أو ARP tools.

---

### 14. `RaGotchi` *(نسخة Eye of Ra من Brucegotchi / Pwnagotchi)*
- شخصية كرتونية بـ Faces ومشاعر بتلف على قنوات الـ Wi-Fi أوتوماتيك في 3 مراحل:
  1. **RECON**: تلف وتكتشف الـ APs.
  2. **INTERACT**: تحاول تلقط Handshakes.
  3. **ADVERTISE**: تبعت PwnGrid Beacons عشان تتعرف على أجهزة Pwnagotchi / RaGotchi تانية.
- لما تدوس `SEL` جواه: **`Find friends`**، **`Pwngrid spam`**، **`All Ch: ON/OFF`** (تبدّل بين قنوات 1/6/11 بس أو كل القنوات)، و **`Main Menu`**.

---

### 15. `Config` *(إعدادات الـ Wi-Fi)*
جواها:
- **`Change MAC`**: تغيّر الـ MAC Address بتاع الـ Wi-Fi (`Default MAC` / `Set MAC` / `Random MAC`).
- **`Add Evil Wifi` / `Remove Evil Wifi`**: تضيف أو تمسح أسماء شبكات جاهزة لاستخدامها في `Evil Portal`.
- **`SSH/Telnet Log ON/OFF`**: تشغيل/إيقاف تسجيل الـ Logs.
- **`Evil Wifi Settings`**: إعدادات متقدمة للـ Evil Portal (`Set Gateway IP`, `Password Mode`, `Rename /creds`, `Allow /creds access`, `Rename /ssid`, `Allow /ssid access`, `Display endpoints`).
- **`Hidden Networks: ON/OFF`**: تخلي الـ Scan يظهر الشبكات المخفية ولا لأ.

---

## ثانياً: قايمة `Bluetooth` (BLE) (كل أوبشن واللي جواه)

> **ملاحظة مهمة:** على الـ CYD (بدون PSRAM)، الـ Firmware دلوقتي بيقفل الـ Wi-Fi أوتوماتيك أول ما تدخل أي أوبشن Bluetooth عشان يفضّي الـ RAM لـ NimBLE، ويرجّعها تاني لما تخرج.

### 1. `Disconnect` *(تظهر بس لو الـ CYD متصل حالياً بجهاز كـ BLE HID)*
- بيفصل اتصال الـ Bluetooth الحالي ويقفل الـ NimBLE stack ويمسح الـ HID instance.

---

### 2. `BLE Discovery` *(مسح أجهزة الـ Bluetooth Low Energy)*
- بيعمل Active BLE Scan لمدة 5 ثواني ويجيبلك كل الأجهزة اللي حواليك (سماعات، ساعات، موبايلات، AirTags...) مترتبة من الأقرب/الأقوى إشارة (`RSSI`) للأبعد.
- اللي جواه بعد ما يخلص المسح:
  - **`Export All to SD`**: يحفظ كل الأجهزة اللي اتلقطت في ملف على الـ microSD.
  - **أي جهاز في القائمة**: لو دوست عليه يفتحلك شاشة **`EYE OF RA // BLE DEVICE`** فيها الاسم والـ MAC والـ RSSI وتقدر تعمل Export للجهاز ده لوحده.

---

### 3. `Media Cmds` *(ريموت تحكم في الميديا عن طريق Bluetooth)*
- بيحوّل الـ CYD لكيبورد/ريموت BLE (باسم `Keyboard_6f` و MAC شبه Logitech) أول ما تقترن بيه من موبايلك أو اللابتوب:
  - تقدر تتحكم في **Play / Pause**، **Volume Up / Down**، **Next / Previous Track**، و **Mute** من شاشة الـ CYD.

---

### 4. `iBeacon` *(محاكاة جهاز Apple iBeacon)*
- بيخلي الـ CYD يبث إشارة **Apple iBeacon** (`EyeOfRa`, UUID ثابت) عشان تشوف إزاي الـ BLE Beacons بتشتغل وبتتلقط على تطبيقات زي nRF Connect.
- دوس أي زرار أو `ESC` عشان توقف البث.

---

### 5. `Bad BLE` *(تشغيل سكريبتات DuckyScript عن طريق Bluetooth — BadUSB لاسلكي)*
- بتختار ملف سكريبت (`.txt` DuckyScript) من على الـ **SD Card** أو **LittleFS**.
- الـ CYD بيعلن عن نفسه كـ Bluetooth Keyboard، وأول ما الجهاز المستهدف (لابتوبك/موبايلك في الـ Lab) يتصل بيه وتدوس `SEL`، الـ CYD بيكتب الأوامر اللي جوه السكريبت أوتوماتيك بسرعة *(ودلوقتي الـ Key Delay مضبوط أوتوماتيك على `50ms` على الأقل عشان مفيش حروف تضيع)*.

---

### 6. `BLE Keyboard` *(كيبورد Bluetooth يدوي)*
- بيخلي الـ CYD يشتغل كـ **Bluetooth Keyboard** حقيقي؛ تقترن بيه من موبايلك أو اللابتوب، وأي حاجة تكتبها على كيبورد الـ CYD التاتش تتبعت وتتكتب لايف على الجهاز المتصل بيه.

---

### 7. `BLE Spam` *(إرسال إعلانات Pairing وهمية — للتوعية في الـ Lab فقط)*
بيبعت BLE Advertising packets مزيفة بتظهر Pop-up notifications على الأجهزة القريبة عشان توضيح خطورة إعلانات الـ BLE المفتوحة، وجواه 8 أنواع:
1. **`Apple Pairing Prompt`**: يطلع Pop-up اقتران AirPods / Beats / Apple TV على أجهزة iPhone القريبة.
2. **`Apple Action Modal`**: يطلع نوافذ Apple Actions (زي AppleTV Setup / Transfer Number / New AirTag).
3. **`Apple Not Your Device`**: يطلع إشعار `"Not Your AirPods / Device"`.
4. **`Android Device Alert`**: يطلع إشعارات **Google FastPair** (سماعات Pixel Buds / JBL / Sony / Bose...) على موبايلات Android.
5. **`Windows Swift Pair`**: يطلع إشعار **Swift Pair** على أجهزة Windows 10/11 (بأسماء جاهزة أو اسم مخصص تكتبه أنت بـ `+ Add New Custom Name`).
6. **`Samsung BLE Spam`**: يطلع إشعارات **Samsung EasySetup** (Galaxy Buds / Galaxy Watch) على موبايلات Samsung.
7. **`BLE Beacon Spam`**: يبعت أسماء أجهزة BLE عشوائية أو مخصصة في قائمة الـ Bluetooth.
8. **`Random / All`**: يخلط بين كل الأنواع اللي فوق عشوائي ورا بعض.

- **شاشة الـ Config قبل ما يبدأ أي Spam**:
  - **`Adv ms`**: مدة بث كل باكيت.
  - **`Gap ms`**: الوقت بين كل باكيت والتاني.
  - **`TX Power`**: قوة الإرسال (`MAX` / `HIGH` / `MEDIUM` / `LOW`).
  - **`MAC Rand`**: كل كام باكيت يغيّر الـ MAC Address بتاعه.
  - **`[ Start ]`**: يبدأ الإرسال، و **`ESC`** يوقفه.

---

### 8. `BLE Suite` *(مجموعة أدوات اختبار وتقييم أمان الـ BLE المتقدمة)*
لما تدخلها بتعمل Scan وتختار جهاز هدف (Target) وبعدين تطبق عليه واحد من 12 موديول:
1. **`Quick Vulnerability Scan`**: فحص سريع للثغرات الشائعة والخدمات المفتوحة على الجهاز.
2. **`Deep Device Profiling`**: تحليل عميق لكل الـ GATT Services و Characteristics والـ UUIDs بتاعة الجهاز.
3. **`FastPair Attack Suite`**: اختبارات أمان بروتوكول Google FastPair.
4. **`HFP (Hands-Free) Suite`**: اختبارات متعلقة ببروتوكول سماعات المكالمات.
5. **`Audio Suite`**: اختبارات متعلقة بأجهزة الصوت والـ BLE Audio.
6. **`HID Attack Suite`**: اختبارات متعلقة بأجهزة الإدخال (Keyboards/Mice).
7. **`Memory Corruption Suite`**: اختبارات إرسال بايلودات غير طبيعية لاكتشاف أخطاء الذاكرة في الـ BLE stack.
8. **`DoS Attacks`**: اختبارات ضغط/إغراق اتصالات على جهاز BLE معين.
9. **`Payload Delivery`**: إرسال بايلودات اختبارية لخدمات GATT القابلة للكتابة.
10. **`Testing Tools`**: أدوات مساعدة لاختبار الاتصال والقراءة/الكتابة على الـ Characteristics.
11. **`Universal Attack Chain`**: سلسلة اختبارات شاملة ورا بعض على الجهاز المستهدف.
12. **`BLE Sniffer`**: مراقب لايف لباكيتات الـ BLE Advertising اللي حواليك (من غير ما يتصل بجهاز).

---

### 9. `Presenter mode` *(ريموت برزنتيشن PowerPoint / Slides)*
- بيحوّل الـ CYD لـ **Clicker / Presentation Remote** عن طريق Bluetooth!
- تقترن بيه من اللابتوب اللي عليه العرض بتاع المعرض:
  - **`NEXT` / `SEL`**: يقلب للشريحة اللي بعدها (`Right Arrow`) ويشغّل تايمر للعرض على الشاشة.
  - **`PREV`**: يرجع للشريحة اللي قبلها (`Left Arrow`).
  - **`ESC`**: يقفل وضع البرزنتيشن ويفصل الـ BLE.

---

## ملخص سريع للاستخدام في المعرض (AXIS Exhibition)
- **الديمو الأساسي (الأهم):** `WiFi` → `3-CYD Crypto Link` (`Transceiver` على CYD #1 و #2، و `CYD #3: Passive Sniffer` على CYD #3).
- **اختيار قناة فاضية في القاعة:** `WiFi` → `Channel Analyzer`.
- **ديمو مسح آمن للـ Wi-Fi والـ BLE مع Export للـ SD:** `WiFi` → `Wi-Fi Survey (Lab)` و `BLE` → `BLE Discovery`.
- **التحكم في السلايدز بتاعتك وقت المناقشة:** `BLE` → `Presenter mode`.
