/*
 * hospital_logic.c
 * Implements Haversine distance, priority scoring, sorting, and JSON output
 * for the live-location Nearby Hospital Prioritization & Route Mapper.
 */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "hospital_logic.h"

#define EARTH_RADIUS_KM 6371.0
#define PI 3.14159265358979323846

static double deg_to_rad(double deg) {
    return deg * (PI / 180.0);
}

/*
 * Initializes 6 sample nearby hospitals.
 * (Coordinates can be around any city; default set around Bengaluru/generic metro)
 */
void init_hospitals(Hospital hospitals[], int *count) {
    Hospital sample[MAX_HOSPITALS] = {
        { 1, "City General Hospital",     12.9716, 77.5946, 12, 5, 0, 0, 0, 0, 0, 0 },
        { 2, "Eastside Urgent Care",      12.9784, 77.6408,  8, 2, 0, 0, 0, 0, 0, 0 },
        { 3, "Westbrook Medical Center",  12.9610, 77.5500,  5, 4, 0, 0, 0, 0, 0, 0 },
        { 4, "Southbridge Trauma Clinic", 12.9352, 77.6245,  3, 5, 0, 0, 0, 0, 0, 0 },
        { 5, "Riverfront Community Hosp", 12.9900, 77.5700, 15, 3, 0, 0, 0, 0, 0, 0 },
        { 6, "Hilltop Memorial",          12.9500, 77.6100,  0, 4, 0, 0, 0, 0, 0, 0 }
    };

    *count = MAX_HOSPITALS;
    for (int i = 0; i < MAX_HOSPITALS; i++) {
        hospitals[i] = sample[i];
    }
}

/*
 * Calculates great-circle distance in kilometers using the Haversine formula.
 */
double haversine_km(double lat1, double lon1, double lat2, double lon2) {
    double dLat = deg_to_rad(lat2 - lat1);
    double dLon = deg_to_rad(lon2 - lon1);

    double a = sin(dLat / 2.0) * sin(dLat / 2.0) +
               cos(deg_to_rad(lat1)) * cos(deg_to_rad(lat2)) *
               sin(dLon / 2.0) * sin(dLon / 2.0);
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return EARTH_RADIUS_KM * c;
}

/*
 * Evaluates distance, beds, and trauma rating for a given severity (1..3).
 */
void score_hospitals(Hospital hospitals[], int count, double user_lat, double user_lon, int severity) {
    for (int i = 0; i < count; i++) {
        Hospital *h = &hospitals[i];
        h->distance_km = haversine_km(user_lat, user_lon, h->lat, h->lon);
        /* Estimate ~35 km/h average city ambulance speed */
        h->est_minutes = (h->distance_km / 35.0) * 60.0;

        /* 1. Distance Score (max 40 pts) */
        h->dist_component = 40.0 - (h->distance_km * 2.5);
        if (h->dist_component < 0.0) h->dist_component = 0.0;

        /* 2. Bed Score (max 25 pts) */
        if (h->available_beds <= 0) {
            h->bed_component = 0.0;
        } else {
            h->bed_component = h->available_beds * 2.5;
            if (h->bed_component > 25.0) h->bed_component = 25.0;
        }

        /* 3. Trauma Capability Score (max 35 pts) */
        if (severity == 1) {
            h->trauma_component = 15.0 + (h->trauma_rating * 4.0);
        } else if (severity == 2) {
            h->trauma_component = h->trauma_rating * 6.0;
            if (h->trauma_rating < 3) h->trauma_component -= 10.0;
        } else {
            h->trauma_component = h->trauma_rating * 7.0;
            if (h->trauma_rating < 4) h->trauma_component -= 15.0;
        }
        if (h->trauma_component < 0.0) h->trauma_component = 0.0;

        h->priority_score = h->dist_component + h->bed_component + h->trauma_component;
    }
}

/*
 * Sorts hospitals in descending order of priority_score (simple bubble sort).
 */
void sort_hospitals_by_priority(Hospital hospitals[], int count) {
    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            if (hospitals[j].priority_score < hospitals[j + 1].priority_score) {
                Hospital tmp = hospitals[j];
                hospitals[j] = hospitals[j + 1];
                hospitals[j + 1] = tmp;
            }
        }
    }
}

static void append_fmt(char *buf, int max_len, int *pos, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(buf + *pos, max_len - *pos, fmt, args);
    va_end(args);
    if (written > 0 && (*pos + written) < max_len) {
        *pos += written;
    }
}

/*
 * Serializes ranked hospitals and route summary into a JSON string.
 */
void build_route_json(
    char *out_json,
    int max_len,
    double user_lat,
    double user_lon,
    int severity,
    const Hospital hospitals[],
    int count
) {
    int pos = 0;
    out_json[0] = '\0';

    append_fmt(out_json, max_len, &pos,
               "{\"user\":{\"lat\":%.6f,\"lon\":%.6f,\"severity\":%d},\"hospitals\":[",
               user_lat, user_lon, severity);

    for (int i = 0; i < count; i++) {
        const Hospital *h = &hospitals[i];
        append_fmt(out_json, max_len, &pos,
                   "{\"rank\":%d,\"id\":%d,\"name\":\"%s\",\"lat\":%.6f,\"lon\":%.6f,"
                   "\"beds\":%d,\"trauma\":%d,\"distanceKm\":%.2f,\"estMinutes\":%.1f,"
                   "\"distScore\":%.1f,\"bedScore\":%.1f,\"traumaScore\":%.1f,\"priorityScore\":%.1f}%s",
                   i + 1, h->id, h->name, h->lat, h->lon,
                   h->available_beds, h->trauma_rating, h->distance_km, h->est_minutes,
                   h->dist_component, h->bed_component, h->trauma_component, h->priority_score,
                   (i < count - 1) ? "," : "");
    }

    append_fmt(out_json, max_len, &pos, "]}");
}
