// Decomment to DEBUG
//#define DEBUG_API
//#define DEBUG_GRID
//#define DEBUG_WIFI

// Customize with your settings
#include "TOCUSTOMIZE.h"

#include <GxEPD.h>
#include <GxDEPG0213BN/GxDEPG0213BN.h>
#include <GxIO/GxIO_SPI/GxIO_SPI.h>
#include <GxIO/GxIO.h>
#include <WiFi.h>
#include <MyDumbWifi.h>
#include <MyTimeLibrary.h>

#include <ArduinoJson.h>
#include <HTTPClient.h>

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>

#define USER_AGENT "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
const int TIMEOUT = 60000;

const char *ntpServer = "pool.ntp.org";

// ESP32 battery
const int PIN_BAT = 35;        // adc for bat voltage
const float VOLTAGE_100 = 4.2; // Full battery curent li-ion
const float VOLTAGE_0 = 3.5;   // Low battery curent li-ion
int batteryPercentage = 0;
float batteryVoltage = 0.0;

GxIO_Class io(SPI, /*CS=5*/ SS, /*DC=*/17, /*RST=*/16);
GxEPD_Class display(io, /*RST=*/16, /*BUSY=*/4);

// In case of errors
int currentLinePos = 0;
int hourChangeDisplay = 20;

//Time lib
MyTimeLibrary tl;


// HA Datas
String entityId[3] = {
    "sensor.puissance_production_solaire",
    "sensor.shellypro3em_ecc9ffe74dd0_energy_meter_2_puissance",
    "sensor.dtu_production_solaire"};
String values[3] = {"", "", ""};

// put function declarations here:
void drawLine(int x0, int y0, int y1, int y2);
void updateBatteryPercentage(int &percentage, float &voltage);
void displayLine(String text);
void displayInfo(bool night);
void goToDeepSleepUntilNextWakeup();
void drawDebugGrid();
bool initializeTime();

String getApiState(String entity);

void drawLine(int x0, int y0, int x1, int y1)
{
  display.drawLine(x0, y0, x1, y1, GxEPD_BLACK);
}

void setup()
{

  setlocale(LC_TIME, "fr_FR.UTF-8");

  Serial.begin(115200);

  Serial.println("Starting...\n");

  // Gathering battery level (ESP32)
  updateBatteryPercentage(batteryPercentage, batteryVoltage);

  // Initialize display
  display.init();
  display.fillScreen(GxEPD_WHITE);
  display.setTextColor(GxEPD_BLACK);
  Serial.println("Starting...");
  Serial.println("Battery:");

  char line[24];
  sprintf(line, "%5.3fv (%d%%)", batteryVoltage, batteryPercentage);
  Serial.println(line);
  // Connect to WiFi
  MyDumbWifi mdw;


#ifdef DEBUG_WIFI
  mdw.setDebug(true);
#endif
  if (!mdw.connectToWiFi(wifi_ssid, wifi_key))
  {
    displayLine("Error connecting wifi");
  }
  else
  {
    // Initialiser l'heure
    if (!initializeTime())
    {
      Serial.println("Erreur de synchronisation NTP: passage en deep sleep pendant 1 minute.");
      displayLine("Err de conn ou de synchro: deep sleep.");
      display.update();
      // Deep sleep for 1 minut
      esp_sleep_enable_timer_wakeup(1 * 60 * 1000000LL);
      esp_deep_sleep_start();
    }
    else
    {
      String result = "-1";
      int indexcall = 0;
      while (indexcall < 3)
      {

        result = "-1";
        int cpt = 0;
        while (result == "-1" && cpt < 3)
        {
          String tempEntityId = entityId[indexcall];
#ifdef DEBUG_API
          Serial.print("getState :");
          Serial.print(cpt);
          Serial.println("/3");
          Serial.print("tempEntityId :");
          Serial.println(tempEntityId);
#endif

          result = getApiState(tempEntityId);
          values[indexcall] = result;
          cpt++;
        }

        indexcall++;
      }
    }

    Serial.println("Start display");
#ifdef DEBUG_GRID
    drawDebugGrid();
#endif
    struct tm timeinfo = tl.getTimeWithDelta(0);
    displayInfo(timeinfo.tm_hour >= hourChangeDisplay);
  }
  display.update();

  goToDeepSleepUntilNextWakeup();
}

void updateBatteryPercentage(int &percentage, float &voltage)
{
  // Lire la tension de la batterie
  voltage = analogRead(PIN_BAT) / 4096.0 * 7.05;
  percentage = 0;
  if (voltage > 1)
  { // Afficher uniquement si la lecture est valide
    percentage = static_cast<int>(2836.9625 * pow(voltage, 4) - 43987.4889 * pow(voltage, 3) + 255233.8134 * pow(voltage, 2) - 656689.7123 * voltage + 632041.7303);
    // Ajuster le pourcentage en fonction des seuils de tension
    if (voltage >= VOLTAGE_100)
    {
      percentage = 100;
    }
    else if (voltage <= VOLTAGE_0)
    {
      percentage = 0;
    }
  }
}

void displayLine(String text)
{
  if (currentLinePos > 150)
  {
    currentLinePos = 0;
    display.fillScreen(GxEPD_WHITE);
  }
  display.setTextColor(GxEPD_BLACK);
  display.setCursor(10, currentLinePos);
  display.print(text);
  currentLinePos += 10;
}

void drawBatteryLevel(int batteryTopLeftX, int batteryTopLeftY, int percentage)
{
  // Draw battery Level
  const int nbBars = 4;
  const int barWidth = 3;
  const int batteryWidth = (barWidth + 1) * nbBars + 2;
  const int barHeight = 4;
  const int batteryHeight = barHeight + 4;

  // Horizontal
  drawLine(batteryTopLeftX, batteryTopLeftY, batteryTopLeftX + batteryWidth, batteryTopLeftY);
  drawLine(batteryTopLeftX, batteryTopLeftY + batteryHeight, batteryTopLeftX + batteryWidth, batteryTopLeftY + batteryHeight);
  // Vertical
  drawLine(batteryTopLeftX, batteryTopLeftY, batteryTopLeftX, batteryTopLeftY + batteryHeight);
  drawLine(batteryTopLeftX + batteryWidth, batteryTopLeftY, batteryTopLeftX + batteryWidth, batteryTopLeftY + batteryHeight);
  // + Pole
  drawLine(batteryTopLeftX + batteryWidth + 1, batteryTopLeftY + 1, batteryTopLeftX + batteryWidth + 1, batteryTopLeftY + (batteryHeight - 1));
  drawLine(batteryTopLeftX + batteryWidth + 2, batteryTopLeftY + 1, batteryTopLeftX + batteryWidth + 2, batteryTopLeftY + (batteryHeight - 1));

  int i, j;
  int nbBarsToDraw = round(percentage / 25.0);
  for (j = 0; j < nbBarsToDraw; j++)
  {
    for (i = 0; i < barWidth; i++)
    {
      drawLine(batteryTopLeftX + 2 + (j * (barWidth + 1)) + i, batteryTopLeftY + 2, batteryTopLeftX + 2 + (j * (barWidth + 1)) + i, batteryTopLeftY + 2 + barHeight);
    }
  }
}


void displayInfo(bool night)
{
  // Landscape
  const int rotation = 1;
  display.setRotation(rotation);

  // esp32 batterie level
  drawBatteryLevel(220, 110, batteryPercentage);

  display.drawRoundRect(5, 10, 245, 115, 8, GxEPD_BLACK);
  display.drawRoundRect(6, 11, 243, 113, 8, GxEPD_BLACK);

  // draw refresh date time
  display.setFont(&FreeSans9pt7b);
  display.setCursor(125, 25);
  String tmpDate = tl.getFullDateStringAddDelta(true, 0);
  tmpDate.remove(0,4);
  tmpDate.remove(tmpDate.length() - 3);
  display.print(tmpDate);

  String tmpWh = values[2];
  tmpWh = tmpWh.substring(0, tmpWh.length() - 2);


  if (night)
  {
    display.setFont(&FreeSans12pt7b);
    display.setCursor(10, 60);
    display.print("Production du jour :");

    display.setFont(&FreeSansBold18pt7b);
    display.setCursor(10, 90);
    display.print(tmpWh + " Wh");
  }
  else
  {
    display.setFont(&FreeSans12pt7b);
    display.setCursor(10, 30);
    display.print("Solaire :");

    display.setFont(&FreeSansBold18pt7b);
    display.setCursor(10, 60);
    display.print(values[0] + " W");

    display.drawRoundRect(145, 29, 100, 45, 8, GxEPD_BLACK);
  
    display.setFont(&FreeSans9pt7b);
    display.setCursor(150, 46);
    display.print("Total :");

    display.setFont(&FreeSans12pt7b);
    display.setCursor(150, 65);
    display.print(tmpWh + " Wh");

    display.setFont(&FreeSans12pt7b);
    display.setCursor(10, 85);
    display.print("Enedis :");

    display.setFont(&FreeSansBold18pt7b);
    display.setCursor(10, 115);
    display.print(values[1] + " W");    
  }
}

bool initializeTime()
{
  // If connected to WiFi, attempt to synchronize time with NTP
  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println("Tentative de synchronisation NTP...");
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", ntpServer); // Configure time zone to adjust for daylight savings

    const int maxNTPAttempts = 5;
    int ntpAttempts = 0;
    time_t now;
    struct tm timeinfo;
    while (ntpAttempts < maxNTPAttempts)
    {
      time(&now);
      localtime_r(&now, &timeinfo);

      if (timeinfo.tm_year > (2016 - 1900))
      { // Check if the year is plausible
        Serial.println("NTP time synchronized!");
        return true;
      }

      ntpAttempts++;
      Serial.println("Attente de la synchronisation NTP...");
      delay(2000); // Delay between attempts to prevent overloading the server
    }

    Serial.println("Échec de synchronisation NTP, utilisation de l'heure RTC.");
  }

  // Regardless of WiFi or NTP sync, try to use RTC time
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0))
  { // Immediately return the RTC time without waiting
    if (timeinfo.tm_year < (2016 - 1900))
    { // If year is not plausible, RTC time is not set
      Serial.println("Échec de récupération de l'heure RTC, veuillez vérifier si l'heure a été définie.");
      return false;
    }
  }

  Serial.println("Heure RTC utilisée.");
  return true;
}

String getApiState(String entity)
{
  String url;
  String state = "-1";
  if (WiFi.status() == WL_CONNECTED)
  {
    HTTPClient http;
    String bearer = "Bearer " + homeAssistantToken;

    url = homeAssistantInstance + "/api/states/" + entity;

#ifdef DEBUG_API
    Serial.println(url);
#endif
    http.begin(url);
    http.setTimeout(TIMEOUT);
    http.setUserAgent(USER_AGENT);
    http.addHeader("Content-type", "application/json");
    http.addHeader("Authorization", bearer);
    http.addHeader("Accept", "application/json");

    int httpCode = http.GET();

    Serial.print("getApiStates httpcode : ");
    Serial.println(httpCode);
    if (httpCode == 200)
    {
      DynamicJsonDocument doc(1024);
      String payload = http.getString();
#ifdef DEBUG_API
      Serial.println("body :");
      Serial.println(payload);
      Serial.print("payload length (max 1024) : ");
      Serial.println(payload.length());
#endif
      deserializeJson(doc, payload);
      state = doc["state"].as<String>();
    }
  }
#ifdef DEBUG_API
  Serial.print("Result :");
  Serial.println(state);
#endif
  return state;
}

void drawDebugGrid()
{
  int gridSpacing = 10; // Espacement entre les lignes de la grille
  int screenWidth = 122;
  int screenHeight = 250;

  Serial.print("Width : ");
  Serial.print(screenWidth);
  Serial.print(" Eight : ");
  Serial.println(screenHeight);

  // Dessiner des lignes verticales
  for (int x = 0; x <= screenWidth; x += gridSpacing)
  {
    drawLine(x, 0, x, screenHeight);
  }

  // Dessiner des lignes horizontales
  for (int y = 0; y <= screenHeight; y += gridSpacing)
  {
    drawLine(0, y, screenWidth, y);
  }
}

void goToDeepSleepUntilNextWakeup()
{

  time_t sleepDuration;
  struct tm timeinfo = tl.getTimeWithDelta(0);
  if (timeinfo.tm_hour > hourChangeDisplay)
  {
    // on redémarre demain à 8h
    struct tm nextDayTime = timeinfo;
    nextDayTime.tm_mday += 1; // Ajouter un jour
    nextDayTime.tm_hour = 7;
    nextDayTime.tm_min = 0;
    nextDayTime.tm_sec = 0;
    mktime(&nextDayTime);                         // Normaliser la structure tm après modification manuelle
    time_t nextWakeupTime = mktime(&nextDayTime); // mktime will handle the end of month/year

    // Convertir le temps de réveil en structure tm pour l'affichage
    struct tm *nextWakeupTm = localtime(&nextWakeupTime);
    char buffer[64];
    strftime(buffer, sizeof(buffer), "%A, %B %d %Y %H:%M:%S", nextWakeupTm);

    // Afficher la prochaine date de réveil
    Serial.print("L'heure du prochain réveil est : ");
    Serial.println(buffer);

    // Calculer la durée de sommeil en secondes
    time_t now;
    time(&now);
    sleepDuration = nextWakeupTime - now;
  }
  else
  {
    sleepDuration = WAKEUP_INTERVAL;
  }
  Serial.print("Sleeping duration (seconds): ");
  Serial.println(sleepDuration);

  // Configure wake up
  esp_sleep_enable_timer_wakeup(sleepDuration * 1000000ULL);
  esp_deep_sleep_start();
}

void loop()
{
  // put your main code here, to run repeatedly:
}
