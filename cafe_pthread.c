#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>

// ================= System Settings (Do Not Modify) =================

#define M 3             // Waiting lane size
#define N 5             // Order rail size
#define K 2             // Number of baristas
#define TOTAL_CARS 15   // Total number of cars to simulate

// ================= Synchronization Variables and Shared Resources =================

// Drive-thru lane variables
pthread_mutex_t lane_mutex;
sem_t cars_in_lane;   // Number of waiting cars
sem_t taker_ready;    // Signal that the order taker is ready
int waiting_cars = 0; // Current number of cars in the waiting lane

int lane_queue[M];    // Waiting lane queue
int lane_in = 0, lane_out = 0;

// Kitchen area variables
pthread_mutex_t rail_mutex;
sem_t empty_slots;    // Number of empty slots on the rail
sem_t filled_slots;   // Number of orders on the rail
int rail_count = 0;   // Current number of orders on the rail

int rail_queue[N];    // Order rail queue
int rail_in = 0, rail_out = 0;

// Helper function to print the current time
void print_time() {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    printf("[%02d:%02d:%02d] ", t->tm_hour, t->tm_min, t->tm_sec);
}

// ================= Thread Functions =================

// 1. Car customer thread
void* car_thread(void* arg) {
    int car_id = *(int*)arg;
    int should_honk = 0;

    print_time();
    printf("Car [%d]: Trying to enter the drive-thru lane.\n", car_id);

    pthread_mutex_lock(&lane_mutex);

    // If the waiting lane is full, the car leaves immediately
    if (waiting_cars >= M) {
        print_time();
        printf("Car [%d]: The waiting line is too long. Driving away.\n", car_id);
        pthread_mutex_unlock(&lane_mutex);
        pthread_exit(NULL);
    }

    // Enter the waiting lane
    lane_queue[lane_in] = car_id;
    lane_in = (lane_in + 1) % M;
    waiting_cars++;

    print_time();
    printf("Car [%d]: Entered the waiting lane. (Current waiting cars: %d)\n", car_id, waiting_cars);

    // If this is the first car, the order taker may be sleeping
    if (waiting_cars == 1) {
        should_honk = 1;
    }

    pthread_mutex_unlock(&lane_mutex);

    if (should_honk) {
        print_time();
        printf("Car [%d]: Honk honk! Waking up the order taker.\n", car_id);
    }

    // Notify the order taker that a car has arrived
    sem_post(&cars_in_lane);

    pthread_exit(NULL);
}

// 2. Order taker thread
void* taker_thread(void* arg) {
    (void)arg;

    while (1) {
        print_time();
        printf("Order Taker: No cars. Turning off the microphone and waiting.\n");

        // Wait until a car arrives
        sem_wait(&cars_in_lane);

        pthread_mutex_lock(&lane_mutex);

        int car_id = lane_queue[lane_out];
        lane_out = (lane_out + 1) % M;
        waiting_cars--;

        pthread_mutex_unlock(&lane_mutex);

        print_time();
        printf("Order Taker: Starting to take order from Car [%d].\n", car_id);

        // Order time: 1 to 2 seconds
        sleep(rand() % 2 + 1);

        print_time();
        printf("Order Taker: Finished taking order from Car [%d]. Sending order to the rail.\n", car_id);

        // Check whether the rail is full
        if (sem_trywait(&empty_slots) != 0) {
            if (errno == EAGAIN) {
                print_time();
                printf("Order Taker: The order rail is full. Waiting.\n");
                sem_wait(&empty_slots);
            }
        }

        pthread_mutex_lock(&rail_mutex);

        rail_queue[rail_in] = car_id;
        rail_in = (rail_in + 1) % N;
        rail_count++;

        print_time();
        printf("Order Taker: Registered Car [%d]'s order on the rail. (Current rail orders: %d)\n",
               car_id, rail_count);

        pthread_mutex_unlock(&rail_mutex);

        // Notify baristas that an order has been added
        sem_post(&filled_slots);
    }

    return NULL;
}

// 3. Barista thread
void* barista_thread(void* arg) {
    int barista_id = *(int*)arg;
    const char* menu = "Iced Americano";

    while (1) {
        // Wait until an order is available
        sem_wait(&filled_slots);

        pthread_mutex_lock(&rail_mutex);

        int car_id = rail_queue[rail_out];
        rail_out = (rail_out + 1) % N;
        rail_count--;

        print_time();
        printf("Barista [%d]: Taking Car [%d]'s order from the rail. (Current rail orders: %d)\n",
               barista_id, car_id, rail_count);

        pthread_mutex_unlock(&rail_mutex);

        // Free one slot on the rail
        sem_post(&empty_slots);

        print_time();
        printf("Barista [%d]: Starting to make [%s] for Car [%d].\n", barista_id, menu, car_id);

        // Preparation time: at least 3 seconds
        sleep(rand() % 3 + 3);  // 3 to 5 seconds

        print_time();
        printf("Barista [%d]: Finished making [%s] for Car [%d]!\n", barista_id, menu, car_id);
    }

    return NULL;
}

// ================= Main Function (Do Not Modify) =================
int main() {
    time_t seed = time(NULL);
    srand(seed);
    
    printf("[SEED] Random verification seed value: %lu\n", seed);

    // Initialize mutexes and semaphores
    pthread_mutex_init(&lane_mutex, NULL);
    pthread_mutex_init(&rail_mutex, NULL);

    sem_init(&cars_in_lane, 0, 0);
    sem_init(&taker_ready, 0, 0);
    sem_init(&empty_slots, 0, N);
    sem_init(&filled_slots, 0, 0);

    pthread_t taker;
    pthread_t baristas[K];
    pthread_t cars[TOTAL_CARS];
    int barista_ids[K];
    int car_ids[TOTAL_CARS];

    // Create order taker thread
    pthread_create(&taker, NULL, taker_thread, NULL);
    
    // Create barista threads
    for (int i = 0; i < K; i++) {
        barista_ids[i] = i + 1;
        pthread_create(&baristas[i], NULL, barista_thread, &barista_ids[i]);
    }

    // Simulate random car arrivals
    for (int i = 0; i < TOTAL_CARS; i++) {
        car_ids[i] = i + 1;
        pthread_create(&cars[i], NULL, car_thread, &car_ids[i]);
        usleep((rand() % 1500 + 500) * 1000);
    }

    // Wait until all cars have entered and been processed
    for (int i = 0; i < TOTAL_CARS; i++) {
        pthread_join(cars[i], NULL);
    }

    // Wait until baristas finish remaining orders
    sleep(10);
    print_time();
    printf("Closing today's business.\n");

    // Release resources
    pthread_mutex_destroy(&lane_mutex);
    pthread_mutex_destroy(&rail_mutex);
    sem_destroy(&cars_in_lane);
    sem_destroy(&taker_ready);
    sem_destroy(&empty_slots);
    sem_destroy(&filled_slots);

    return 0;
}