# Custom functions for BSB-LAN

BSB-LAN allows to add custom functions through the following files:

`BSB_LAN_custom_global.h` -> This file allows you to add global variables.  
`BSB_LAN_custom_setup.h` -> This file is called at the end of the `setup()` function.  
`BSB_LAN_custom.h` -> This file is called with every iteration of the `loop()` function.  
  
In this folder, we collect scripts which add a certain functionality that is too specific to be added to the core functionality of BSB-LAN, but can be added through BSB-LAN's custom functions scripts.  
To use these scripts, you have to copy the files of the example you want to use to BSB-LAN's main directory (where also `BSB_LAN.ino` and `BSB_LAN_config.h` can be found).

Theoretically, you can use several of these custom functions at the same time, and sometimes it's as easy as just copy-pasting each code segment one after the other for each file. But do take note that this is similar to writing code for BSB-LAN itself, so be aware of what you are doing.
**Please understand that we cannot give any individual support in case of errors or problems!**

## DHT22 sensor controls fan

This script reads the temperatures from two DHT22 sensors (one outside and one inside) and turns on a fan connected to GPIO 6 in case the absolute inside humidity is higher than the absolute outside humidity and the inside temperature is higher than 15 degrees celsius.

## Emulation of Room Unit and Presence Buttons

With these two sets of scripts, BSB-LAN can emulate a room unit if you add one or more sensors and push-buttons.
The following functions are implemented in the code:
* Emulation of Room Unit:
  * Integration fo connected sensors for measuring and transmitting the room temperature(s) to the desired heating circuit(s)
* Emulation of Presence Buttons:
  * Triggering a DHW push by using a push-button
  * Using the presence function for the heating circuits 1-3 by using a push-button (automatic detection of the present state with the corresponding change between comfort and reduced mode in the automatic mode).  

More details can be found in the README file in each folder.

## Enable IPv6

The three commands contained in this script are executed at the end of the setup() function and will enable the IPv6 stack for
Ethernet, WiFi STA and WiFi AP modes. You can keep all three lines even if you only use one of the network interfaces.  
Please note: IPv6 support is still limited in BSB-LAN. Especially functions such as Trusted IP or DHCP still expect IPv4 addresses.
No further support is provided at this time until further notice.

## Export parameters as CSV

Unlike the other scripts, this is not C code but a single HTML page. Upload `csv-export.html` to `/bsb-web/` and open it in the browser. It queries the values of all parameters (or selected categories) with the existing JSON commands and saves them as a CSV file. No change to the firmware is needed. See the README in the folder for details.

## Map DS18B20 sensors to custom floats

This script takes the readings of DS18B20 sensors and writes them to the custom floats parameters (20700 and above) for easier access.

## Modbus Interface

This set of scripts enable BSB-LAN to be accessed via Modbus. Parameters can be read and written. However, take note that no data type conversion takes place in this script, so only unsigned 16-bit integer values will be transmitted correctly. All other kinds of data types will have to be encoded/decoded accordingly. If you can live with sending/receiving temperature values with their decimal places removed, you can use this script for example to set setpoint temperatures, query outside temperatures or change operation modes without having to worry about conversions.

## Monitor Error Broadcasts

Using the file `BSB_LAN_custom_GetMessage.h`, broadcast messages can be monitored, such as the error broadcasts in this example.  
Use this to create notifications in case an error is reported.

## OCI700 Remote

This code is mainly published for transparency reasons. We are using this together with a local OCI700 interface and the ACS790 software to access a remote heating system and extract its parameters in case a device-specific parameter list can not be generated. Other uses are theoretically possible, but probably not very useful.

## Push notifications for changed parameters

There are two ways to get notified for changed parameters: The first one, using `BSB_LAN_custom_global.h` and `BSB_LAN_custom.h` monitors selected parameters (defined in `pushParameters`) and sends a push notification once a change occurs. The other one uses `BSB_LAN_custom_GetMessage` and monitors all parameter changes that occur due to a SET command. This can be helpful if several houses share one LPB bus, and you want to make sure no one is messing with your parameters.  
Both approaches can be used to send an alarm if the error or maintenance code changes, for example. The scripts works with pushsafer.com, but it should be easy to adapt it to other services by adjusting the variables below. There is one hard-coded check in `BSB_LAN_custom.h` and `BSB_LAN_custom_GetMessage.h`, respectively, that checks for the result string containing `success` or `error` which might have to  be adjusted for the debug messages to work, but it won't do any harm to leave it as it is if debug output is not needed.

## Send NTP time to heater

This script connects to an NTP time server and writes the accurate time to the heater's internal clock.

## Send room temperature based on MAX thermostats

This script collects the current temperature of registered MAX! thermostats, calculates an avaerage and sends this average as the current room temperature to the heater (via parameter 10000).
