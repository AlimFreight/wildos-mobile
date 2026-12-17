#pragma once

class Telegram;

// --demo: the Conversation board's people and messages, fed through the
// same update path TDLib uses, for screenshots and trying the app without
// an account. Nothing reaches the network; the title says "(demo)".
void loadDemo(Telegram *tg);
// A message from Ana that arrives as a notification, to try Reply on.
void demoNotification(Telegram *tg);
