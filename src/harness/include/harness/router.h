#ifndef HARNESS_ROUTER_H
#define HARNESS_ROUTER_H

/* dethrace-wide: asks the home router to let the others in from the internet (UPnP). Only when the player wants it; the opening is closed again at the end,
 * and if the game cannot do that any more, the router does after two hours. Never waits, except for a moment in Router_Close. */

typedef enum tRouter_state {
    eRouter_off,
    eRouter_asking,
    eRouter_open,        /* and Router_Address says where */
    eRouter_open_inside, /* open, but the router itself has no address in the internet: the provider shares one between many homes (or there are two routers) */
    eRouter_none,        /* no router answers: it can't do this, or it is switched off there */
    eRouter_refused,
    eRouter_taken /* the port goes to another computer already */
} tRouter_state;

/* Starts to ask for the UDP port; Router_Service goes on with it. Closes by itself at the end of the program */
void Router_Open(int pPort);
void Router_Service(void); /* often */
void Router_Close(void);
tRouter_state Router_State(void);
const char* Router_Address(void); /* "80.1.2.3:12286", "" = not known */

/* This computer in the local network: "192.168.1.20", "" = none. Sends nothing */
const char* Router_LocalAddress(void);

#endif
