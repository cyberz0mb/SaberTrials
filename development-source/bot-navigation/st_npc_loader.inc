/* Included by NPC_stats.c after the existing NPC parsers. */
#include <limits.h>
#include <stdlib.h>

void NPC_FreeParms(void)
{
	if (NPCParms != npcEmptyParms) {
		free(NPCParms);
		NPCParms = npcEmptyParms;
	}
}

static char *NPC_ListParmFiles(int *count)
{
	int capacity = 4096;
	for (;;) {
		int i;
		char *names = (char *)malloc(capacity);
		char *end = names;
		if (!names) {
			trap->Error(ERR_DROP, "Out of memory listing NPC definition files");
			return NULL;
		}
		*count = trap->FS_GetFileList("ext_data/NPCs", ".npc", names, capacity);
		for (i = 0; i < *count; ++i) {
			end += strlen(end) + 1;
		}
		/* FS_GetFileList stops at the first name that won't fit and reserves
		   two more bytes. Enough room for any legal path proves completion. */
		if (capacity - (end - names) >= MAX_OSPATH + 2) {
			return names;
		}
		free(names);
		if (capacity > INT_MAX / 2) {
			trap->Error(ERR_DROP, "Cannot represent the NPC filename list");
			return NULL;
		}
		capacity *= 2;
	}
}

void NPC_LoadParms(void)
{
	int i, count, loaded = 0;
	char *names, *name;
	char *text = NULL;
	size_t used = 0, capacity = 0;

	NPC_FreeParms();
	names = NPC_ListParmFiles(&count);
	if (!names) {
		return;
	}
	name = names;
	for (i = 0; i < count; ++i, name += strlen(name) + 1) {
		fileHandle_t file;
		size_t needed;
		int length = trap->FS_Open(va("ext_data/NPCs/%s", name), &file, FS_READ);
		if (length < 0) {
			Com_Printf("Could not read NPC definition file %s\n", name);
			continue;
		}
		/* Allow for the separator and terminator even on the last file. */
		if (used > (size_t)-1 - (size_t)length - 2) {
			trap->FS_Close(file);
			free(text);
			free(names);
			trap->Error(ERR_DROP, "NPC definition text exceeds addressable memory");
			return;
		}
		needed = used + (size_t)length + 2;
		if (needed > capacity) {
			size_t next = capacity && capacity <= (size_t)-1 / 2 ? capacity * 2 : needed;
			char *larger;
			if (next < needed) {
				next = needed;
			}
			larger = (char *)realloc(text, next);
			if (!larger) {
				trap->FS_Close(file);
				free(text);
				free(names);
				trap->Error(ERR_DROP, "Out of memory loading NPC definitions");
				return;
			}
			text = larger;
			capacity = next;
		}
		trap->FS_Read(text + used, length, file);
		trap->FS_Close(file);
		text[used + length] = '\0';
		used += COM_Compress(text + used);
		text[used++] = '\n';
		text[used] = '\0';
		++loaded;
	}
	free(names);
	if (text) {
		NPCParms = text;
	}
	Com_Printf("Loaded %d NPC definition files\n", loaded);
}
