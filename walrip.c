#define _GNU_SOURCE
#include "da.h"
#include "json.h"
#include <asm-generic/errno-base.h>
#include <errno.h>
#include <libgen.h>
#include <linux/limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <pthread.h>

#include <semaphore.h>

typedef enum {
  ENON = 0,

  EUSE = 1,
  ESEM = 2,
  ESYS = 3,
  EARG = 4,
} e_walrip_t;

void err_exit(e_walrip_t err, const char *const fmt, ...) {

  char msg[4096];

  va_list args;
  va_start(args, fmt);
  vsnprintf(msg, 4096, fmt, args);
  va_end(args);

  char *emsg = NULL;
  switch (err) {
  case ENON:
  default:
    emsg = "Unknown Error";
  }
  assert(emsg != NULL && "emsg == NULL");

  if (errno) {
    fprintf(stderr, "[!] FATAL ERROR\n[!] %s: %s [errno=%d][strerrno=%s]\n\n",
            emsg, msg, errno, strerror(errno));
  } else {
    fprintf(stderr, "[!] FATAL ERROR\n[!] %s: %s\n\n", emsg, msg);
  }

  exit(err);
}

void usage() {
  fprintf(stderr, "Usage: walrip [options]\n");
  fprintf(stderr, "Options:\n");
  fprintf(stderr, "\t-t, --threads <INT>\t\tSet the number of concurrent "
                  "processes to use\n");
  fprintf(stderr,
          "\t-f, --frames <INT>\t\tSet the number of frames to output\n");
  fprintf(stderr,
          "\t-s, --source <STR>\t\tPath to the video file to rip from\n");
  fprintf(
      stderr,
      "\t-o, --output <STR>\t\tPath to the directory to put the images in\n");

  exit(EUSE);
}

typedef char outputpath_t[PATH_MAX];

typedef struct args_t {
  char *source;
  char *output;
  int threadCount;
  int frameCount;
  bool verbose;
} args_t;

args_t args_load(int argc, char **argv) {

  args_t args = {
      .source = malloc(sizeof(char) * PATH_MAX),
      .output = malloc(sizeof(char) * PATH_MAX),
      .threadCount = 16,
      .frameCount = 100,
  };

  strcpy(args.output, "./outputs");

  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "--source")) {
      if (i + 1 < argc)
        i++;
      else
        usage();

      if (realpath(argv[i], args.source) == NULL) {
        err_exit(EARG, "Failed to resolve source path");
      }
    } else if (!strcmp(argv[i], "-o") || !strcmp(argv[i], "--output")) {
      if (i + 1 < argc)
        i++;
      else
        usage();

      args.output = argv[i];
    } else if (!strcmp(argv[i], "-t") || !strcmp(argv[i], "--threads")) {
      if (i + 1 < argc)
        i++;
      else
        usage();
      args.threadCount = atoi(argv[i]);
      if (args.threadCount <= 0)
        usage();
    } else if (!strcmp(argv[i], "-f") || !strcmp(argv[i], "--frames")) {
      if (i + 1 < argc)
        i++;
      else
        usage();
      args.frameCount = atoi(argv[i]);
      if (args.frameCount <= 0)
        usage();
    } else {
      usage();
    }
  }

  if (args.source == NULL || strlen(args.source) == 0)
    usage();

  if (access(args.output, F_OK) != 0) {
    if (mkdir(args.output, 0700) < 0) {
      err_exit(ESYS, "Failed to create output directory!");
    }
  }

  if (realpath(args.output, args.output) == NULL) {
    err_exit(EARG, "Failed to resolve output path");
  }

  return args;
}
void args_free(args_t args) {
  free(args.source);
  free(args.output);
}

static sem_t sem;

outputpath_t *prepare_output_paths(args_t *args) {
  outputpath_t *outputPaths = malloc(sizeof(outputpath_t) * args->frameCount);

  char *sourceName_ = basename(args->source);
  char *sourceName = malloc(sizeof(char) * strlen(sourceName_) + 1);
  strcpy(sourceName, sourceName_);

  // remove anything after the last `.`
  for (int i = strlen(sourceName); i > 0; i--) {
    if (sourceName[i] == '.') {
      sourceName[i] = 0;
      break;
    }
  }

  for (int i = 0; i < args->frameCount; i++) {
    snprintf(outputPaths[i], PATH_MAX, "%s/%s_%05d.png", args->output,
             sourceName, i);
  }

  free(sourceName);

  return outputPaths;
}

DA_T(string_t, char);
DA_T(commandbuffer_t, char);
#define sb_append_s(SB, S)                                                     \
  do {                                                                         \
    da_append_many(SB, S, strlen(S));                                          \
    da_append(SB, ' ');                                                        \
    da_reserve((SB), (SB)->count + 1);                                         \
    (SB)->items[(SB)->count] = 0;                                              \
  } while (0)

struct json_object_element_s *getElement(struct json_object_s *parent,
                                         const char *const name) {

  struct json_object_element_s *item = parent->start;
  for (int i = 0; i < parent->length; i++) {
    if (!strcmp(item->name->string, name)) {
      break;
    }
    item = item->next;
    if (item == NULL) {
      return NULL;
    }
  }

  return item;
}

int prepare_get_duration_seconds(args_t *args) {

  commandbuffer_t command = {0};

  sb_append_s(&command, "ffprobe");
  sb_append_s(&command, "-v quiet");
  sb_append_s(&command, "-print_format json");
  sb_append_s(&command, "-show_format");
  sb_append_s(&command, "-select_streams v");
  sb_append_s(&command, args->source);

  FILE *fp = popen(command.items, "r");

  da_free(command);

  if (fp == NULL) {
    err_exit(ESYS, "Failed to spawn ffprobe subprocess");
  }
  string_t ffprobe_stdout = {0};
  char line[1024];
  while (fgets(line, sizeof(line), fp) != NULL) {
    da_append_many(&ffprobe_stdout, line, strlen(line));
  }

  if (ferror(fp)) {
    pclose(fp);
    err_exit(ESYS, "Error running ffprobe subprocess");
  }

  pclose(fp);

  // from here
  json_value_t *root = json_parse(ffprobe_stdout.items, ffprobe_stdout.count);
  assert(root->type == json_type_object);
  struct json_object_s *rootObject = ((struct json_object_s *)root->payload);
  struct json_object_element_s *formatElement =
      getElement(rootObject, "format");
  assert(formatElement->value->type == json_type_object);
  struct json_object_s *format =
      ((struct json_object_s *)formatElement->value->payload);
  struct json_object_element_s *durationElement =
      getElement(format, "duration");
  assert(durationElement->value->type == json_type_string);
  json_string_t *durationString =
      (json_string_t *)durationElement->value->payload;
  // to here
  // is just `jq .format.duration`

  double durationFloat = atof(durationString->string);
  int durationInt = (int)round(durationFloat);
  free(root);
  da_free(ffprobe_stdout);

  return durationInt;
}

typedef struct threadargs_t {
  int idx;
  int offset;
  outputpath_t *outputPath;
  char *sourcePath;
} threadargs_t;

atomic_int COMPLETED_FRAMES;

static void *thread(void *_a0) {
  threadargs_t args = *(threadargs_t *)_a0;

  if (sem_wait(&sem) == -1) {
    err_exit(ESEM, "Error waiting for semaphore");
  }

  commandbuffer_t command = {0};
  sb_append_s(&command, "ffmpeg");
  sb_append_s(&command, "-loglevel error");
  sb_append_s(&command, "-accurate_seek");
  sb_append_s(&command, "-ss");
  char offsetString[64];
  snprintf(offsetString, 64, "%d", args.offset);
  sb_append_s(&command, offsetString);
  sb_append_s(&command, "-i");
  sb_append_s(&command, args.sourcePath);
  sb_append_s(&command, "-frames:v 1");
  sb_append_s(&command, "-y");
  sb_append_s(&command, (char *)args.outputPath);

  FILE *fp = popen(command.items, "r");
  if (!fp) {
    err_exit(ESYS, "Error spawning ffmpeg subprocess");
  }

  if (ferror(fp)) {
    pclose(fp);
    err_exit(ESYS, "Error running ffmpeg subprocess");
  }

  pclose(fp);
  da_free(command);

  if (sem_post(&sem) == -1) {
    err_exit(ESEM, "Error releasing semaphore");
  }
  COMPLETED_FRAMES++;

  return NULL;
}

struct threadctx_t {
  bool finished;
  pthread_t thread;
  threadargs_t args;
};

struct threadctx_t *threads_init(args_t args, outputpath_t *outputPaths,
                                 int stepSize) {

  struct threadctx_t *threads =
      malloc(sizeof(struct threadctx_t[args.frameCount]));

  for (int i = 0; i < args.frameCount; i++) {
    threads[i] = (struct threadctx_t){
        .finished = false,
        .args =
            {
                .idx = i,
                .offset = i * stepSize,
                .outputPath = &outputPaths[i],
                .sourcePath = args.source,
            },
        .thread = -1,
    };

    if (pthread_create(&threads[i].thread, NULL, thread,
                       (void *)&threads[i].args) != 0) {
      err_exit(ESYS, "Error spawning thread");
    }
  }

  return threads;
}

int main(int argc, char **argv) {
  const char *const loadBearingColonThree = ":3";

  if (strcmp(loadBearingColonThree, ":3"))
    usage();

  args_t args = args_load(argc, argv);
  outputpath_t *outputPaths = prepare_output_paths(&args);
  int durationSeconds = prepare_get_duration_seconds(&args);
  int stepSize = durationSeconds / args.frameCount;

  if (sem_init(&sem, 0, args.threadCount) == -1) {
    err_exit(ESEM, "Failed to initialize semaphore");
  }

  struct threadctx_t *threads = threads_init(args, outputPaths, stepSize);

  // TODO: make this polling
  int leases;
  do {
    for (int i = 0; i < args.frameCount; i++) {
      if (threads[i].finished)
        continue;

      int joinResult = pthread_tryjoin_np(threads[i].thread, NULL);
      if (joinResult == EBUSY) {
      } else if (joinResult != 0) {
        err_exit(ESYS, "Error joining thread");
      } else {
        threads[i].finished = true;
      }
    }
    sem_getvalue(&sem, &leases);

    fprintf(stderr, "[%d / %d]\r", COMPLETED_FRAMES, args.frameCount);
  } while (leases < args.threadCount);

  free(threads);
  free(outputPaths);
  sem_destroy(&sem);
  args_free(args);
  return 0;
}
