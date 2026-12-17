#pragma once

/*
 * The one seam between km-seal's protocol code and the transport, so the
 * host test can put a fake TA behind the same code that runs on the phone.
 */

/* A fresh channel to com.android.trusty.keymaster: an fd, or -errno. */
int km_open_channel(const char *dev);

int km_seal_main(int argc, char **argv);
