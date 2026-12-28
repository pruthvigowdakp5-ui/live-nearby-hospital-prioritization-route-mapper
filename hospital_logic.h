#ifndef HOSPITAL_LOGIC_H
#define HOSPITAL_LOGIC_H

#define MAX_HOSPITALS 6

/* Represents a hospital and its computed route + priority results */
typedef struct {
    int id;
    char name[80];
    double lat;
    double lon;
    int available_beds;
    int trauma_rating; /* 1 (Basic) to 5 (Full Level-1 Trauma) */
    double distance_km;
    double est_minutes;
    double priority_score;
    double dist_component;
    double bed_component;
    double trauma_component;
} Hospital;

/* Initializes sample nearby hospitals */
void init_hospitals(Hospital hospitals[], int *count);

/* Calculates great-circle distance in kilometers using the Haversine formula */
double haversine_km(double lat1, double lon1, double lat2, double lon2);

/* Evaluates distance, beds, and trauma rating for a given severity (1..3) */
void score_hospitals(Hospital hospitals[], int count, double user_lat, double user_lon, int severity);

/* Sorts hospitals in descending order of priority_score */
void sort_hospitals_by_priority(Hospital hospitals[], int count);

/* Serializes ranked hospitals and route summary into a JSON string */
void build_route_json(
    char *out_json,
    int max_len,
    double user_lat,
    double user_lon,
    int severity,
    const Hospital hospitals[],
    int count
);

#endif
