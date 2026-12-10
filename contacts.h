#ifndef CONTACTS_H
#define CONTACTS_H
#include <stdbool.h>
#include <stdint.h>

/* Contacts come from the file "contacts.csv" in the Bluetooth file store (userfs). One contact per line:
 *     Name,Number          e.g.   Pranav Shastry,+17205551234
 * The separator can be a comma, a tab (pasted from Excel) or a semicolon. Numbers with letters (Excel's 9.20E+11) are skipped. Quotes around a field are allowed, a header line (a number field with no digit) and a UTF-8 BOM are skipped,
 * lines can end in LF or CRLF. Non-ASCII letters in names are replaced by '?', the display font is ASCII only.
 * The list is sorted by name (case-insensitive). */
#define CONTACTS_MAX        64u
#define CONTACT_NAME_MAX    23u
#define CONTACT_NUM_MAX     20u
#define CONTACTS_FILE       "contacts.csv"
#define CONTACTS_FILE_MAX   8192u

typedef struct { char name[CONTACT_NAME_MAX + 1u]; char number[CONTACT_NUM_MAX + 1u]; } contact_t;

uint16_t         contacts_parse(const char *text, uint32_t len);   /* replaces the list, returns the count */
bool             contacts_load(void);                               /* reads contacts.csv from the file store */
const char      *contacts_name_for(const char *number);            /* name of the contact with this number (+1 720 / 720 / (720) match), or NULL */
uint16_t         contacts_count(void);
const contact_t *contacts_get(uint16_t i);

#endif
