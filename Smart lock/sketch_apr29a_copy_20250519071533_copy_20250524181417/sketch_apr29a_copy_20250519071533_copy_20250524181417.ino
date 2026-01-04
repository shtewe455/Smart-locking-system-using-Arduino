/*
 * نظام التحكم الآمن باستخدام RFID وكلمة المرور
 * 
 * المكونات الرئيسية:
 * - قارئ RFID (MFRC522) للتعرف على البطاقات
 * - لوحة مفاتيح 4x4 لإدخال كلمة المرور
 * - شاشة LCD 16x2 لعرض المعلومات
 * - مودم SIM800L لإرسال رسائل SMS
 * - حساس ضوء (LDR) للتحكم التلقائي في الإضاءة
 * - قفل كهربائي، أجراس، ومصابيح LED للإشارة
 * 
 * الوظائف الرئيسية:
 * 1. مصادقة مزدوجة (بطاقة RFID + كلمة مرور)
 * 2. إرسال تنبيهات SMS عند الأحداث المهمة
 * 3. تحكم تلقائي في إضاءة المكان حسب مستوى الضوء
 * 4. حماية ضد التخمين بعدد محاولات محدود
 * 5. واجهة مستخدم واضحة عبر شاشة LCD
 */

#include <SPI.h>                // مكتبة لناقل SPI للاتصال بقارئ RFID
#include <MFRC522.h>            // مكتبة لقارئ RFID من نوع MFRC522
#include <Wire.h>               // مكتبة للاتصال عبر بروتوكول I2C
#include <LiquidCrystal_I2C.h>  // مكتبة للشاشة LCD المتصلة عبر I2C
#include <Keypad.h>             // مكتبة للوحة المفاتيح

// تعريف المنافذ والمكونات
#define sim800 Serial1          // استخدام Serial1 للاتصال بمودم SIM800L
#define SS_PIN 53               // منفذ Slave Select (SS) لقارئ RFID
#define RST_PIN 49              // منفذ Reset لقارئ RFID
#define LOCK_PIN 30             // منفذ التحكم في القفل الكهربائي
#define BUZZER_PIN 31           // منفذ الجرس الصوتي
#define RED_LED_PIN 2           // منفذ LED الأحمر (للإشارة إلى الخطأ)
#define YELLOW_LED_PIN 3        // منفذ LED الأصفر (للتحذير)
#define GREEN_LED_PIN 4         // منفذ LED الأخضر (للنجاح)
#define LDR_PIN A0              // منفذ حساس الضوء (LDR)
#define LIGHT_PIN 5             // منفذ التحكم في إضاءة المكان
#define LIGHT_THRESHOLD 700     // القيمة الحدية للضوء (أعلى = أكثر ظلاماً)
#define LIGHT_DELAY 5000        // زمن التأخير قبل تشغيل/إطفاء الإضاءة (5 ثواني)

// تهيئة كائنات الأجهزة
MFRC522 rfid(SS_PIN, RST_PIN);  // إنشاء كائن لقارئ RFID
LiquidCrystal_I2C lcd(0x27, 16, 2); // إنشاء كائن للشاشة LCD (عنوان I2C 0x27، 16 عمود، 2 سطر)

// هيكل بيانات لحفظ معلومات البطاقات المسموح بها
struct UserCard {
  byte uid[4];  // معرف البطاقة (4 بايت)
  String name;  // اسم المستخدم
};

// قائمة البطاقات المسموح بها مع أسماء المستخدمين
UserCard allowedCards[] = {
  {{0x93, 0xBF, 0xB1, 0xFD}, "Ali"},     // بطاقة المستخدم علي
  {{0x1A, 0xD4, 0xA3, 0x04}, "Hattem"}   // بطاقة المستخدم حاتم
};

const String adminPhone = "+218916306183"; // رقم هاتف المسؤول للإشعارات
const String adminPhone2 = "+21892874842"; // رقم هاتف المسؤول للإشعارات
const String adminPhone3 = "+218923142468"; // رقم هاتف المسؤول للإشعارات☻
UserCard currentUser; // متغير لحفظ بيانات المستخدم الحالي

// إعدادات لوحة المفاتيح
const byte ROWS = 4; // عدد صفوف لوحة المفاتيح
const byte COLS = 4; // عدد أعمدة لوحة المفاتيح

// تعديل ترتيب منافذ الصفوف والأعمدة
char keys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},  // R1 → 22
  {'4', '5', '6', 'B'},  // R2 → 23
  {'7', '8', '9', 'C'},  // R3 → 24
  {'*', '0', '#', 'D'}   // R4 → 25
};

// تحديد أرجل الصفوف (R1 إلى R4)
byte rowPins[ROWS] = {22, 23, 24 ,25 };

// تحديد أرجل الأعمدة (C1 إلى C4)
byte colPins[COLS] = {26, 27, 28, 29};

// تهيئة كائن لوحة المفاتيح
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// إعدادات كلمة المرور
String correctPassword = "1234"; // كلمة المرور الصحيحة
String enteredPassword = "";     // متغير لحفظ كلمة المرور المدخلة
int attempts = 0;                // عداد لعدد المحاولات الفاشلة
const int maxAttempts = 4;       // الحد الأقصى لعدد المحاولات المسموح بها

// متغيرات حالة النظام
bool rfidDetected = false;               // هل تم التعرف على بطاقة صالحة؟
unsigned long lastActionTime = 0;        // وقت آخر نشاط للمستخدم
const unsigned long timeoutDuration = 15000; // مدة المهلة قبل إلغاء العملية (15 ثانية)
unsigned long darkStartTime = 0;         // وقت بدء الظلام (لحساس الضوء)
unsigned long lightStartTime = 0;        // وقت بدء الإضاءة (لحساس الضوء)
bool lightOn = false;                    // حالة الإضاءة الحالية

/**
 * دالة الإعداد الأولي - يتم تنفيذها مرة واحدة عند بدء التشغيل
 */
void setup() {
  // حجز مساحة في الذاكرة لكلمة المرور المدخلة
  enteredPassword.reserve(16);
  
  // تهيئة المنافذ الرقمية
  pinMode(LOCK_PIN, OUTPUT);     // منفذ القفل كمخرج
  pinMode(BUZZER_PIN, OUTPUT);   // منفذ الجرس كمخرج
  pinMode(RED_LED_PIN, OUTPUT);  // منفذ LED الأحمر كمخرج
  pinMode(YELLOW_LED_PIN, OUTPUT); // منفذ LED الأصفر كمخرج
  pinMode(GREEN_LED_PIN, OUTPUT); // منفذ LED الأخضر كمخرج
  pinMode(LIGHT_PIN, OUTPUT);    // منفذ الإضاءة كمخرج

  // الحالة الابتدائية للمنافذ
  digitalWrite(LOCK_PIN, HIGH);  // القفل مغلق في البداية (نظام NO)
  digitalWrite(BUZZER_PIN, LOW); // إيقاف الجرس
  digitalWrite(LIGHT_PIN, LOW);  // إطفاء الإضاءة

  // بدء الاتصال التسلسلي مع الحاسوب
  Serial.begin(9600);
  Serial.println("System Initializing...");

  // بدء الاتصال مع مودم SIM800L
  sim800.begin(9600);
  Serial.println("Initializing GSM Module...");

  // تهيئة مودم SIM800L
  sendAT("AT", "OK", 2000);          // اختبار استجابة المودم
  sendAT("AT+CMGF=1", "OK", 1000);   // ضبط المودم في وضع النص (SMS)
  sendAT("AT+CPIN?", "READY", 1000); // التحقق من وجود شريحة SIM
  sendAT("AT+CSCS=\"GSM\"", "OK", 1000); // تعيين ترميز الأحرف لـ GSM

  // التحقق من تسجيل المودم في الشبكة
  Serial.println("Checking Network Registration...");
  sim800.println("AT+CREG?");
  delay(3000);
  while (sim800.available()) {
    Serial.write(sim800.read());
  }

  // تهيئة قارئ RFID
  SPI.begin();          // بدء ناقل SPI
  rfid.PCD_Init();      // تهيئة قارئ RFID
  Serial.println("RFID Reader Ready");

  // تهيئة شاشة LCD
  lcd.init();           // تهيئة الشاشة
  lcd.backlight();      // تشغيل إضاءة الخلفية
  lcd.print("Ready to scan"); // عرض رسالة الترحيب
  Serial.println("System Ready");
}

/**
 * الدالة الرئيسية - يتم تنفيذها بشكل متكرر
 */
void loop() {
  unsigned long now = millis(); // الحصول على الوقت الحالي

  // التحقق من جودة الإشارة كل 5 ثواني
  static unsigned long lastSignalCheck = 0;
  if (now - lastSignalCheck > 5000) {
    checkSignalQuality();
    lastSignalCheck = now;
  }

  // قراءة قيمة حساس الضوء
  int ldrValue = analogRead(LDR_PIN);
  
  // التحكم التلقائي في إضاءة المكان
  if (ldrValue > LIGHT_THRESHOLD) { // إذا كانت الغرفة مظلمة
    lightStartTime = 0; // إعادة ضبط مؤقت الإضاءة
    
    if (!lightOn && darkStartTime == 0) {
      // بدء حساب وقت الظلام
      darkStartTime = now;
      Serial.println("Darkness detected, starting timer...");
    } 
    else if (!lightOn && now - darkStartTime >= LIGHT_DELAY) {
      // إذا استمر الظلام أكثر من الوقت المحدد، تشغيل الإضاءة
      digitalWrite(LIGHT_PIN, HIGH);
      lightOn = true;
      Serial.println("Light turned ON");
    }
  } 
  else { // إذا كانت الغرفة مضاءة
    darkStartTime = 0; // إعادة ضبط مؤقت الظلام
    
    if (lightOn && lightStartTime == 0) {
      // بدء حساب وقت الإضاءة
      lightStartTime = now;
      Serial.println("Light detected, starting timer...");
    } 
    else if (lightOn && now - lightStartTime >= LIGHT_DELAY) {
      // إذا استمر الضوء أكثر من الوقت المحدد، إطفاء الإضاءة
      digitalWrite(LIGHT_PIN, LOW);
      lightOn = false;
      Serial.println("Light turned OFF");
    }
  }

  // التحقق من انتهاء المهلة إذا لم يكن هناك نشاط
  if (rfidDetected && now - lastActionTime > timeoutDuration) {
    lcd.clear(); 
    lcd.print("Timeout"); // عرض رسالة المهلة
    Serial.println("Session timeout due to inactivity");
    
    rfidDetected = false;
    delay(1500);
    
    lcd.clear(); 
    lcd.print("Ready to scan"); // العودة للحالة الأولية
  }

  // التحقق من وجود بطاقة RFID جديدة
  if (!rfidDetected && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    // طباعة معرف البطاقة على الشاشة التسلسلية
    Serial.print("Detected RFID Card UID:");
    for (byte i = 0; i < rfid.uid.size; i++) {
      Serial.print(rfid.uid.uidByte[i] < 0x10 ? " 0" : " ");
      Serial.print(rfid.uid.uidByte[i], HEX);
    }
    Serial.println();
    
    // التحقق مما إذا كانت البطاقة مسموح بها
    if (isAllowedCard(rfid.uid.uidByte, rfid.uid.size)) {
      lcd.clear(); 
      lcd.print("Access OK"); // عرض رسالة القبول
      Serial.println("Access granted for user: " + currentUser.name);
      
      beepAndLed(200, GREEN_LED_PIN); // إشارة صوتية وضوئية
      delay(200);
      
      lcd.clear(); 
      lcd.print("Enter PASSWORD:"); // طلب إدخال كلمة المرور
      rfidDetected = true; // تم التعرف على بطاقة صالحة
      enteredPassword = ""; // إعادة تعيين كلمة المرور المدخلة
      attempts = 0; // إعادة تعيين عدد المحاولات
      lastActionTime = now; // تحديث وقت آخر نشاط
    } 
    else {
      lcd.clear(); 
      lcd.print("Access Denied"); // عرض رسالة الرفض
      Serial.println("Access denied - Unknown card");
      
      beepAndLed(200, YELLOW_LED_PIN); // إشارة رفض
      delay(1000);
      
      lcd.clear(); 
      lcd.print("Ready to scan"); // العودة للحالة الأولية
    }

    // إيقاف الاتصال بالبطاقة
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

  // إذا تم التعرف على بطاقة صالحة، انتظر إدخال كلمة المرور
  if (rfidDetected) {
    char key = keypad.getKey(); // قراءة الزر المضغوط
    
    if (key) {
      lastActionTime = now; // تحديث وقت آخر نشاط

      if (key == '#') { // إذا ضغط على زر #
     // فتح القفل بعد التحقق من كلمة المرور
if (enteredPassword == correctPassword) {
  lcd.clear();
  lcd.print("Access granted");
unlockDoor();
  
  // إعادة الحالة
  
  enteredPassword = "";
  attempts = 0;
  rfidDetected = false;         // ✅ إعادة السماح بقراءة بطاقة جديدة
  rfid.PCD_Init();              // ✅ إعادة تهيئة قارئ RFID (اختياري لكن مفيد)

  lcd.clear();
  lcd.print("Ready to scan");
}
        else {
          // إذا كانت كلمة المرور خاطئة
          attempts++;
          lcd.clear(); 
          lcd.print("Wrong Password");
          Serial.println("Wrong password attempt #" + String(attempts));
          
          beepAndLed(100, RED_LED_PIN); // إشارة خطأ
          delay(500);
          
          if (attempts >= maxAttempts) {
            // إذا تجاوز عدد المحاولات المسموح بها
            String warningMsg = currentUser.name + " entered wrong password 4 times";
            sendSMS(adminPhone, warningMsg);
           delay(500);
            sendSMS(adminPhone2, warningMsg);
            delay(500);
            sendSMS(adminPhone3, warningMsg);
            Serial.println("Admin alerted about multiple failed attempts");
            
            lcd.clear();
            beepAndLed(200, RED_LED_PIN);
            
            // عرض عد تنازلي للحظر
            for (int i = 10; i > 0; i--) {
              lcd.setCursor(0, 0);
              lcd.print("Access Blocked");
              lcd.setCursor(0, 1);
              lcd.print("Try after: ");
              lcd.print(i);
              lcd.print(" sec");
              delay(1000);
            }
            
            rfidDetected = false;
            lcd.clear();
            lcd.print("Ready to scan");
          } 
          else {
            delay(1000);
            lcd.clear(); 
            lcd.print("Enter PASSWORD:"); // إعادة طلب كلمة المرور
            enteredPassword = ""; // إعادة تعيين كلمة المرور المدخلة
          }
        }
      } 
      else if (key == '*') {
        // إذا ضغط على زر * (مسح)
        if (enteredPassword.length() > 0) {
          enteredPassword.remove(enteredPassword.length() - 1); // حذف آخر حرف
          lcd.setCursor(0, 1);
          lcd.print("                "); // مسح السطر
          lcd.setCursor(0, 1);
          lcd.print(enteredPassword); // إعادة عرض كلمة المرور المتبقية
          Serial.println("User deleted a character from password");
        }
      } 
      else {
        // إذا ضغط على أي زر آخر (أرقام)
        if (enteredPassword.length() < 16) {
          enteredPassword += key; // إضافة الحرف لكلمة المرور
          lcd.setCursor(0,1);
          lcd.print(enteredPassword); // عرض كلمة المرور
        }
      }
    }
  }
}

/**
 * التحقق مما إذا كانت البطاقة مسموح بها
 * @param uid مصفوفة بايتات معرف البطاقة
 * @param uidSize حجم مصفوفة المعرف
 * @return true إذا كانت البطاقة مسموح بها، false إذا لم تكن مسموح بها
 */
bool isAllowedCard(byte *uid, byte uidSize) {
  if (uidSize != 4) return false; // البطاقات في نظامنا تتكون من 4 بايت
  
  // البحث في قائمة البطاقات المسموح بها
  for (int i = 0; i < sizeof(allowedCards)/sizeof(allowedCards[0]); i++) {
    bool match = true;
    
    // مقارنة كل بايت في المعرف
    for (byte j = 0; j < 4; j++) {
      if (uid[j] != allowedCards[i].uid[j]) {
        match = false;
        break;
      }
    }
    
    if (match) {
      currentUser = allowedCards[i]; // حفظ بيانات المستخدم الحالي
      return true;
    }
  }
  return false;
}

/**
 * فتح القفل الكهربائي
 */
void unlockDoor() {
  digitalWrite(LOCK_PIN, LOW); // فتح القفل
  Serial.println("Door unlocked");
  
  beepAndLed(1000, GREEN_LED_PIN); // إشارة نجاح
  delay(300);
  digitalWrite(LOCK_PIN, HIGH);
  sendSMS(adminPhone, "The door has been opened by user: " + currentUser.name);
  delay(500);
            sendSMS(adminPhone2, "The door has been opened by user: " + currentUser.name);
            delay(500);
            sendSMS(adminPhone3, "The door has been opened by user: " + currentUser.name);
}

void beepAndLed(int duration, int led_pin) {
  digitalWrite(BUZZER_PIN, HIGH);
  digitalWrite(led_pin, HIGH);
  delay(duration);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(led_pin, LOW);
}

void sendSMS(String number, String message) {
  Serial.println("Sending to: " + number);
  Serial.println("Message: " + message);
  
  if(!sendAT("AT", "OK", 2000)) {
    Serial.println("Modem not responding");
    return;
  }

  if(!sendAT("AT+CREG?", "+CREG: 0,1", 2000)) {
    Serial.println("Not registered");
    return;
  }

  sendAT("AT+CMGF=1", "OK", 1000);

  sim800.print("AT+CMGS=\"");
  sim800.print(number);
  sim800.println("\"");
  delay(1000);

  if(waitFor(">", 3000)) {
    sim800.print(message);
    sim800.write(26);
    
    if(waitFor("+CMGS:", 10000)) {
      Serial.println("SMS sent");
    } else {
      Serial.println("Send failed");
    }
  } else {
    Serial.println("No > prompt");
  }
}

bool sendAT(String cmd, String expected, unsigned long timeout) {
  sim800.println(cmd);
  return waitFor(expected, timeout);
}

bool waitFor(String expected, unsigned long timeout) {
  unsigned long start = millis();
  String response = "";
  while (millis() - start < timeout) {
    while (sim800.available()) {
      char c = sim800.read();
      response += c;
      if (response.indexOf(expected) != -1) {
        return true;
      }
    }
  }
  Serial.print("Timeout waiting for: ");
  Serial.println(expected);
  return false;
}

void checkSignalQuality() {
  sim800.println("AT+CSQ");
  delay(200);
  Serial.print("Signal Quality Response: ");
  while (sim800.available()) {
    char c = sim800.read();
    Serial.write(c);
  }
  Serial.println(); // سطر جديد بعد الطباعة
}
