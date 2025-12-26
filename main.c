#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <winscard.h>
#include <curl/curl.h>

#define CHECK(f, rv) printf(f ":[0x%08lX] %s\n", rv, pcsc_stringify_error(rv))

struct MemStruct {
  char *memory;
  size_t size;
};

static size_t WriteCallback(void *contents, size_t size, size_t nmemb, void *userp) {
  size_t realsize = size * nmemb;
  struct MemStruct *mem = (struct MemStruct *)userp;
  mem->memory = realloc(mem->memory, mem->size + realsize +1);
  if(mem->memory == NULL) { printf("Out of Memory!\n"); return 0; }
  memcpy(&(mem->memory[mem->size]), contents, realsize);
  mem->size += realsize;
  mem->memory[mem->size] = 0;
  return realsize;
}

int open_door(void) { 
  struct MemStruct resp;
  resp.memory = malloc(1);
  resp.size = 0;

  CURL *curl;
  curl = curl_easy_init();
  if(!curl) { return -1; }
  curl_easy_setopt(curl, CURLOPT_URL, "http://192.168.1.3/cm?cmnd=Power");
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&resp);
  CURLcode curl_rv = curl_easy_perform(curl);
  if(curl_rv == CURLE_OK) {
    printf("%lu bytes: %s\n", (long)resp.size, resp.memory);
    if(resp.size==15) {
      curl_easy_reset(curl);
      curl_easy_setopt(curl, CURLOPT_URL, "http://192.168.1.3/cm?cmnd=Power%20On");
      curl_easy_perform(curl);
      printf("Door Opened\n");
      sleep(3);
      curl_easy_reset(curl);      
      curl_easy_setopt(curl, CURLOPT_URL, "http://192.168.1.3/cm?cmnd=Power%20Off");
      curl_easy_perform(curl);
      printf("Door Closed\n");      
    }
  }
  curl_easy_cleanup(curl);
  if(resp.memory) { free(resp.memory); }

  return 0;
}


int main(void)
{
    LONG rv;
    SCARDCONTEXT hContext;
    SCARDHANDLE connectionHandler;

    setbuf(stdout, NULL);

    rv = SCardEstablishContext(SCARD_SCOPE_USER, NULL, NULL, &hContext);
    if(rv != SCARD_S_SUCCESS) { CHECK("SCardGetStatusChange", rv); }

    SCARD_READERSTATE reader_states[] = {
     { .szReader = "ACS ACR122U 00 00", //mszReaders,
       .pvUserData = NULL,
       .dwCurrentState = SCARD_STATE_UNAWARE,
       .dwEventState = SCARD_STATE_UNAWARE,
     },
    };

    /* first call to get the current state */
    rv = SCardGetStatusChange(hContext, 0, reader_states, 1);
    if(rv != SCARD_S_SUCCESS) { CHECK("SCardGetStatusChange", rv); }
    reader_states[0].dwCurrentState = reader_states[0].dwEventState;

    while(1) {
      rv = SCardGetStatusChange(hContext, INFINITE, reader_states, 1);
      if(rv == SCARD_S_SUCCESS) {
        if (reader_states[0].dwEventState & SCARD_STATE_CHANGED) {
          if (((reader_states[0].dwCurrentState & SCARD_STATE_PRESENT) == 0) && (reader_states[0].dwEventState & SCARD_STATE_PRESENT)) {
            //printf("new card %s ATR:", reader_states[0].szReader);
            //for (int i=0; i<reader_states[0].cbAtr; i++) { printf("%02X ", reader_states[0].rgbAtr[i]); }
            //printf("\n");
            DWORD activeProtocol = -1;
	    LONG status = SCardConnect(hContext, reader_states[0].szReader, SCARD_SHARE_SHARED, SCARD_PROTOCOL_T1, &connectionHandler, &activeProtocol); 
            if(status == SCARD_S_SUCCESS) {
              UCHAR sendBuffer[] = { 0xFF, 0xCA, 0x00, 0x00, 0x04 };
              UCHAR receiveBuffer[32];
              DWORD receiveLength = sizeof(receiveBuffer)/sizeof(receiveBuffer[0]);
              SCARD_IO_REQUEST ioRequest;
              ioRequest.dwProtocol = 1;
              ioRequest.cbPciLength = sizeof(ioRequest);
              rv = SCardTransmit(connectionHandler, SCARD_PCI_T1, sendBuffer, 5, NULL, receiveBuffer, &receiveLength);
              if(rv == SCARD_S_SUCCESS) {
                uint64_t uid = 0;
                for(DWORD i=0; i != receiveLength-2; i++) {
                  uid <<= 8;
		  uid |= receiveBuffer[i];
                }
              printf("UID: %lX\n", uid);

              CURL *curl;
	      curl = curl_easy_init();
	      if(curl) {
	        long http_resp_code;
	        char postfield[128];
	        sprintf(postfield, "value=%lX", uid);
	        curl_easy_setopt(curl, CURLOPT_URL, "https://cosmicfitclub.com/models/nfc/validate");
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postfield);
                CURLcode curl_rv = curl_easy_perform(curl);
	        curl_easy_getinfo (curl, CURLINFO_RESPONSE_CODE, &http_resp_code);
                printf("Response: %ld Return: %d\n", http_resp_code, curl_rv);
		if(http_resp_code==204) { open_door(); }
	      }
	      else { printf("curl failed\n"); }
            }
            else { CHECK("failed getting uid", rv); }	
          }
	  else { printf("failed to connect"); }
	}
        reader_states[0].dwCurrentState = reader_states[0].dwEventState & ~SCARD_STATE_CHANGED;
      }
    }
    else { CHECK("SCardGetStatusChange", rv); }
  }

  rv = SCardReleaseContext(hContext);
  CHECK("SCardReleaseContext", rv);

  return 0;
}
