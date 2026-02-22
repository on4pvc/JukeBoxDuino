#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "DFRobotDFPlayerMini.h"
#include "Adafruit_Keypad.h"
#include <SoftwareSerial.h>

// === LCD ===
LiquidCrystal_I2C lcd(0x27, 20, 4);

// === DFPlayer Mini ===
SoftwareSerial mySoftwareSerial(10, 11); // RX, TX
DFRobotDFPlayerMini myDFPlayer;
const int busyPin = 7;
unsigned long busyLastChange = 0;
const unsigned long debounceDelay = 200;
bool lastBusyState = HIGH;
int currentEQ = 0;
int currentVolume = 20;

// === Monnayeur ===
const int coinPin = 4;
int credit = 0;
bool coinInserted = false;

// === Keypad ===
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {8, 9, 2, 12};
byte colPins[COLS] = {A0, A1, A2, A3};
Adafruit_Keypad customKeypad = Adafruit_Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// === Etat du systeme ===
enum SystemState {
  WAIT_COIN,
  SELECT_TITLES,
  PLAYING
};
SystemState state = WAIT_COIN;

// === Playlist ===
struct SongChoice {
  char lib;
  int number;
};
SongChoice playlist[5];
int queueLength = 0;
bool playing = false;
SongChoice previousSong = {' ', 0};
SongChoice currentSong = {' ', 0};
SongChoice nextSong = {' ', 0};

// === Saisie en cours ===
char selectedLibrary = '\0';
String selectedNumber = "";

void updateLCD() {
  lcd.clear();
  switch (state) {
    case WAIT_COIN:
      lcd.setCursor(0, 0);
      lcd.print("Inserez une piece");
      lcd.setCursor(0, 1);
      lcd.print("Credits: ");
      lcd.print(credit);
      break;

    case SELECT_TITLES:
      lcd.setCursor(0, 0);
      lcd.print("Credits: ");
      lcd.print(credit);
      lcd.setCursor(0, 1);
      lcd.print("Titre ");
      lcd.print(queueLength + 1);
      lcd.print(" / 5");
      lcd.setCursor(0, 2);
      lcd.print("Lib: ");
      lcd.print(selectedLibrary != '\0' ? String(selectedLibrary) : "A B C D ?");
      lcd.setCursor(0, 3);
      lcd.print("Num: ");
      lcd.print(selectedNumber.length() > 0 ? selectedNumber : "_");
      break;

    case PLAYING:
      lcd.setCursor(0, 0);
      lcd.print("Lecture en cours");
      lcd.setCursor(0, 1);
      lcd.print("Titres restants: ");
      lcd.print(queueLength);
      lcd.setCursor(0, 2);
      lcd.print("Credits: ");
      lcd.print(credit);
      lcd.setCursor(0, 3);
      lcd.print(centerText(formatPlaybackLine()));
      break;
  }
}

String padNumber(int num) {
  char buf[4];
  sprintf(buf, "%03d", num);
  return String(buf);
}

String formatPlaybackLine() {
  String prev = (previousSong.lib != ' ') ? String(previousSong.lib) + padNumber(previousSong.number) : "X000";
  String curr = (currentSong.lib != ' ') ? "[" + String(currentSong.lib) + padNumber(currentSong.number) + "]" : "[X000]";
  String next = (nextSong.lib != ' ') ? String(nextSong.lib) + padNumber(nextSong.number) : "X000";
  return prev + ">" + curr + "<" + next;
}

String centerText(String text) {
  int len = text.length();
  int pad = (20 - len) / 2;
  String spaces = "";
  for (int i = 0; i < pad; i++) spaces += " ";
  return spaces + text;
}

void showIntroAnimation() {
  lcd.clear();
  lcd.setCursor(2, 1);
  lcd.print("== JUKEBOX ==");
  lcd.setCursor(0, 2);
  for (int i = 0; i < 20; i++) {
    lcd.print("#");
    delay(50);
  }
  delay(1000);
}

void showStartPlaybackAnimation() {
  lcd.clear();
  lcd.setCursor(0, 1);
  lcd.print("Preparation de votre");
  lcd.setCursor(0, 2);
  lcd.print("playliste en cours...");
  delay(2000);
  lcd.clear();
  lcd.setCursor(3, 1);
  lcd.print("Lecture...");
  for (int i = 0; i < 10; i++) {
    lcd.setCursor(13 + (i % 7), 1);
    lcd.print(".");
    delay(100);
  }
}

void showEndPlaylistAnimation() {
  lcd.clear();
  lcd.setCursor(2, 1);
  lcd.print("Fin Playlist");
  for (int i = 0; i < 3; i++) {
    lcd.setCursor(15, 1);
    lcd.print(".");
    delay(300);
    lcd.setCursor(15, 1);
    lcd.print(" ");
    delay(300);
  }
  myDFPlayer.playFolder(5, 3);
  delay(1000);
}

void setup() {
  Serial.begin(9600);
  mySoftwareSerial.begin(9600);
  lcd.init();
  lcd.backlight();

  pinMode(busyPin, INPUT_PULLUP);
  pinMode(coinPin, INPUT_PULLUP);

  if (!myDFPlayer.begin(mySoftwareSerial)) {
    lcd.setCursor(0, 0);
    lcd.print("Erreur DFPlayer");
    while (true);
  }
  myDFPlayer.volume(currentVolume);
  customKeypad.begin();

  showIntroAnimation();

  randomSeed(analogRead(A5));
  int lib = random(1, 5);
  int songNum = random(1, 251);
  myDFPlayer.playFolder(lib, songNum);
  playing = true;

  delay(3000);
  state = WAIT_COIN;
  updateLCD();
}

void loop() {
  customKeypad.tick();

  if (state == WAIT_COIN && !coinInserted && digitalRead(coinPin) == LOW) {
    credit += 5;
    coinInserted = true;
    state = SELECT_TITLES;
    myDFPlayer.playFolder(5, 1);
    updateLCD();
  }

  if (state == SELECT_TITLES) {
    handleKeypad();
    if (queueLength == 5) {
      showStartPlaybackAnimation();
      state = PLAYING;
      updateLCD();
      startPlaylist();
    }
  }

  if (state == PLAYING) {
    static bool lastBusy = HIGH;
    bool currentBusy = digitalRead(busyPin);

    static unsigned long lastAnim = 0;
if (digitalRead(busyPin) == LOW && millis() - lastAnim > 300) {
  static int frame = 0;
  const char* bars[] = {
    "| | | | | | | |",
    "|   | |   | | |",
    "| |   | |   | |",
    "| | |   | |   |",
    "|   |   |   | |",
    "  | |     | |  "
  };
  lcd.setCursor(0, 1);
  lcd.print("                ");  // Clear line
  lcd.setCursor(1, 1);
  lcd.print(bars[frame]);
  frame = (frame + 1) % 6;
  lastAnim = millis();
}

    if (lastBusy == LOW && currentBusy == HIGH && millis() - busyLastChange > debounceDelay) {
      busyLastChange = millis();
      playing = false;

      if (queueLength > 0) {
        startPlaylist();
      } else {
        showEndPlaylistAnimation();
        state = WAIT_COIN;
        coinInserted = false;
        updateLCD();
      }
    }

    if (lastBusy == HIGH && currentBusy == LOW && millis() - busyLastChange > debounceDelay) {
      busyLastChange = millis();
      playing = true;
    }

    lastBusy = currentBusy;
  }
}

void handleKeypad() {
  while (customKeypad.available()) {
    keypadEvent e = customKeypad.read();
    if (e.bit.EVENT == KEY_JUST_PRESSED) {
      char k = e.bit.KEY;

      if (state == PLAYING && k == '*') {
        currentEQ = (currentEQ + 1) % 6;
        myDFPlayer.EQ(currentEQ);
        return;
      }

      if (state == PLAYING && k == '#') {
        currentVolume += 5;
        if (currentVolume > 30) currentVolume = 5;
        myDFPlayer.volume(currentVolume);
        lcd.setCursor(0, 0);
        lcd.print("Volume: ");
        lcd.print(currentVolume);
        delay(1500);
        updateLCD();
        return;
      }

      if (selectedLibrary == '\0' && isLibraryKey(k)) {
        selectedLibrary = k;
        selectedNumber = "";
        updateLCD();
      } else if (isdigit(k) && selectedLibrary != '\0') {
        selectedNumber += k;
        updateLCD();
      } else if (k == '*' && selectedLibrary != '\0') {
        selectedLibrary = '\0';
        selectedNumber = "";
        updateLCD();
      } else if (k == '#' && selectedLibrary != '\0' && selectedNumber.length() > 0) {
        int num = selectedNumber.toInt();
        if (num > 0 && num <= 250 && queueLength < 5 && credit > 0) {
          playlist[queueLength++] = {selectedLibrary, num};
          myDFPlayer.playFolder(5, 2);
        }
        selectedLibrary = '\0';
        selectedNumber = "";
        updateLCD();
      }
    }
  }
}

bool isLibraryKey(char k) {
  return k == 'A' || k == 'B' || k == 'C' || k == 'D';
}

int libToNum(char lib) {
  switch (lib) {
    case 'A': return 1;
    case 'B': return 2;
    case 'C': return 3;
    case 'D': return 4;
  }
  return 1;
}

void playSong(int folder, int number) {
  myDFPlayer.playFolder(folder, number);

  unsigned long startWait = millis();
  while (digitalRead(busyPin) == HIGH && millis() - startWait < 1000) {
    delay(10);
  }

  playing = true;
  busyLastChange = millis();
}

void startPlaylist() {
  if (queueLength > 0) {
    previousSong = currentSong;
    currentSong = playlist[0];
    nextSong = (queueLength > 1) ? playlist[1] : SongChoice{' ', 0};

    for (int i = 1; i < queueLength; i++) playlist[i - 1] = playlist[i];
    queueLength--;
    playSong(libToNum(currentSong.lib), currentSong.number);
    credit--;
    updateLCD();
  }
}
