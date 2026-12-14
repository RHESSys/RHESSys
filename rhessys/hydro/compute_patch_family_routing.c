/*--------------------------------------------------------------*/
/*					                                            */
/*		compute_patch_family_routing		                    */
/*					                                            */
/*	compute_patch_family_routing.c - routes within patch family	*/
/*					                                            */
/*	NAME						                                */
/*	compute_patch_family_routing.c - routes within patch family	*/
/*					                                            */
/*	SYNOPSIS			                                        */
/*	void compute_patch_family_routing( 	                        */
/*						    struct zone_object *zone)           */
/*										                        */
/*	OPTIONS								                    	*/
/*										                        */
/*										                        */
/*	DESCRIPTION								                    */
/*  For all patch families in a zone, routes water between      */
/*	patches in each patch family. Routing is based on speudo-   */
/*	root access, and has distinct rules for root, unsaturated,  */
/*	and saturaetd zones, and transfers between patches are      */
/*  modified by sh_l and sh_g coefficients.                     */
/*                                                              */
/*	PROGRAMMER NOTES							                */
/*										                        */
/*	July, 2019 William Burke						            */
/*											                    */
/*	Dec 2026 - solutes (landuse msr_solute_transfer_flag = 1):  */
/*	soil NO3, NH4 (sminn), DON and DOC move with the family     */
/*	water transfers, as subsurface lateral routing moves them   */
/*	(update_drainage_land.c, compute_N_leached with the same    */
/*	decay / adsorption parameters). A losing patch releases the */
/*	solute dissolved in the water it loses: water from rz+unsat */
/*	takes the profile from the surface to the water table       */
/*	(s1 = 0, s2 = pre-transfer sat_deficit) at the actual       */
/*	rz+unsat water content (Qout scaled by sat_deficit /        */
/*	(rz+unsat), since the pore water over that range is         */
/*	sat_deficit); water from the sat zone (unmet unsat loss, or */
/*	sat transfers) takes the profile below the water table      */
/*	(s1 = sat_deficit, s2 = soil_water_cap). Releases use the   */
/*	pre-transfer stores and are gated by the losing patch's     */
/*	flag (like sh_l). The family pool goes to the gaining       */
/*	patches in proportion to their water gain (rz+unsat+sat,    */
/*	volume), so mass is conserved; if nothing gains, nothing    */
/*	moves. Pools are bulk soil pools, so gains are added to     */
/*	them directly. Net daily change per patch (kg/m2, + gain):  */
/*	fam_NO3/NH4/DON/DOC_transfer. Only with grow_flag.          */
/*	Note: with msr_sat_transfer_flag = 1 the sat loser update   */
/*	(loop 4) adds sat_transfer (< 0) to sat_deficit, i.e. the   */
/*	loser also gains water, and overwrites the unmet-loss       */
/*	sat_transfer; not changed here.                             */
/*--------------------------------------------------------------*/
#include <stdio.h>
#include <stdlib.h> // i think not needed?
#include <math.h>
#include "rhessys.h"

void compute_patch_family_routing(struct zone_object *zone,
                                  struct command_line_object *command_line,
		                          struct date current_date)
{
    /* Unused parameters retained for interface compatibility: current_date. */
    (void)current_date;

    /*--------------------------------------------------------------*/
    /*	Local function definition.	                          	    */
    /*--------------------------------------------------------------*/

    double Ksat_z_curve(
        int,
        double,
        double,
        double);

    double compute_N_leached(int, double, double, double, double, double, double,
                             double, double, double, double, double, double, double *);

    /*--------------------------------------------------------------*/
    /*	Local variable definition.			                        */
    /*--------------------------------------------------------------*/

    int pf;
    int i;
    int p_ct;            // number of patches in patch family
    int p_ct_incl_sat, p_ct_incl_unsat;       // number of patches in patch family without skipped patches
    double wet_mean_unsat;     // mean wetness for rz+unsat, meters water
    double wet_mean_sat; // mean wetness for sat zone, meters water
    double area_sum_sat, area_sum_unsat;     // sum of areas in patch family
    double wp_mean;      // mean wilting point, meters
    double area_sum_g;   // sum of gaining patches area
    double dL_act;       // sum of (actual) rz+unsat zone loses over family w/ sharing coefs
    double dL_pot;       // sum of (potential) rz+unsat zone loses over family w/o sharing coefs
    double dL_sat_act;   // sum of (actual) sat zone loses over family w/ sharing coefs
    double dL_sat_pot;   // sum of (potential) sat zone loses over family w/ sharing coefs
    double dG_act;       // sum of (actual) rz+unsat zone gains over family w/ sharing coefs
    double dG_pot;       // sum of (potential) rz+unsat zone gains over family w/o sharing coefs
    double dG_sat_act;   // sum of (actual) sat zone gains over family w/ sharing coefs
    double dG_sat_pot;   // sum of (potential) sat zone gains over family w/ sharing coefs
    //double dG_rz;           // delta of gainers root zone, vol water
    //double dG_un;           // delta of gainers unsat zone, vol water
    double unmet_L;  // unmet unsat loss
    double rz_trans, unsat_trans; //intermediate vars for rz and unsat transfer

    // for testing
    // if (current_date.year == 2011 && current_date.month == 3 && current_date.day == 22) {
    //     command_line[0].verbose_flag = -6;
    // } else {
    //     command_line[0].verbose_flag = 0;
    // }

    /*--------------------------------------------------------------*/
    /*	Loop through patch families in the zone   	                */
    /*--------------------------------------------------------------*/
    for (pf = 0; pf < zone[0].num_patch_families; pf++)
    {
        if (command_line[0].verbose_flag == -6) {printf("\n--- Patch Family %d ---\n", zone[0].patch_families[pf][0].family_ID);}

        /*--------------------------------------------------------------*/
        /*	Patch family definitions & initializations                  */
        /*--------------------------------------------------------------*/
        p_ct = zone[0].patch_families[pf][0].num_patches_in_fam; // for simplicity

        /* Definitions */
        int incl_sat[p_ct];          // 0 = skip, 1 = lose, 2 = gain
        int incl_unsat[p_ct];          // 0 = incl, 1 = include, for if sat_deficit is 0
        double ksat[p_ct];       // saturated conductivity - from ksat_z_curve()
        double rz_z_pct[p_ct];   // root zone depth percentage (of total)
        double un_z_pct[p_ct];   // unsat zone depth percentage (of total)
        double dL[p_ct];         // loses of water from rz+unsat from patch, vol water
        double dL_sat[p_ct];     // loses of water from sat from patch, vol water
        double dG[p_ct];         // gains of water from rz+unsat from patch, vol water
        double dG_sat[p_ct];     // gains of water from sat from patch, vol water
        double dL_adj[p_ct];     // adjustment to dL based on difference between dL_act and dG_act, vol water
        double dL_sat_adj[p_ct]; // adjustment to dL_sat based on difference between dL_sat_act and dG_sat_act, vol water
        double wet_unsat[p_ct];  // wetnes in unsat - rz+unsat/satdef
        double pre_sd[p_ct];
        double pre_w[p_ct];

        /* Initializations */
        p_ct_incl_sat = 0;
        p_ct_incl_unsat = 0;
        wet_mean_unsat = 0;
        wet_mean_sat = 0;
        area_sum_sat = 0;
        area_sum_unsat = 0;
        wp_mean = 0;

        dL_act = 0;
        dL_pot = 0;
        dL_sat_act = 0;
        dL_sat_pot = 0;

        dG_act = 0;
        dG_pot = 0;
        dG_sat_act = 0;
        dG_sat_pot = 0;
        area_sum_g = 0;

        /*--------------------------------------------------------------*/
        /*	Loop 1 - Get mean wetness - root+unsat, sat	                */
        /*--------------------------------------------------------------*/
        if (command_line[0].verbose_flag == -6)
        {
            printf("|| Pre-transfer ||\n|  ID  | Include Unsat | Sat |   Area   |   RZ storage   |  UNSAT storage |    Wetness     |     Satdef     |  RZ FieldCap   | RZ z pct | UNSAT z pct|\n");
        }

        for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam; i++)
        {
            /* Initializations */
            zone[0].patch_families[pf][0].patches[i][0].rz_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].unsat_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].sat_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].fam_NO3_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].fam_NH4_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].fam_DON_transfer = 0;
            zone[0].patch_families[pf][0].patches[i][0].fam_DOC_transfer = 0;
            pre_sd[i] = zone[0].patch_families[pf][0].patches[i][0].sat_deficit;
            pre_w[i] = zone[0].patch_families[pf][0].patches[i][0].rz_storage + zone[0].patch_families[pf][0].patches[i][0].unsat_storage;

            // check if sat deficit is >0
            if (zone[0].patch_families[pf][0].patches[i][0].sat_deficit > ZERO)
            {
                incl_unsat[i] = 1;
            }
            else
            {
                incl_unsat[i] = 0;
            }

            // if both sh coefficients are not 0, include patch
            if ((zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].sh_g > 0 ||
                 zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].sh_l > 0) &&
                 zone[0].patch_families[pf][0].num_patches_in_fam > 1)
            {
                // if sharing coefs > 0, include this patch in subsiquent analyses
                incl_sat[i] = 1;

                /* for unsat routing only include patches with sat def greater than 0 (incl_unsat > 0) */
                if (incl_unsat[i] > 0)
                {
                    // incrament mean wetness based on storage (rz+unsat or sat) * area
                    wet_unsat[i] = ((zone[0].patch_families[pf][0].patches[i][0].rz_storage + zone[0].patch_families[pf][0].patches[i][0].unsat_storage) /
                        zone[0].patch_families[pf][0].patches[i][0].sat_deficit);
                    wet_mean_unsat += wet_unsat[i] * zone[0].patch_families[pf][0].patches[i][0].area;
                    // area sum (patch fam without skipped patches)
                    area_sum_unsat += zone[0].patch_families[pf][0].patches[i][0].area;
                    p_ct_incl_unsat += 1;
                }

                wet_mean_sat += zone[0].patch_families[pf][0].patches[i][0].sat_deficit * zone[0].patch_families[pf][0].patches[i][0].area;

                if (zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].msr_sat_transfer_flag > 0)
                {
                    // get ksat -- using sat_deficit_z since that (or rootzone.depth) is what's used as input to compute_unsat_zone_drainage elsewhere
                    ksat[i] = Ksat_z_curve(
                        command_line[0].verbose_flag,
                        zone[0].patch_families[pf][0].patches[i][0].m,
                        zone[0].patch_families[pf][0].patches[i][0].sat_deficit_z,
                        zone[0].patch_families[pf][0].patches[i][0].soil_defaults[0][0].Ksat_0);
                    /* don't share sat if water table at soil depth */
                    if ((zone[0].patch_families[pf][0].patches[i][0].soil_defaults[0][0].soil_depth - zone[0].patch_families[pf][0].patches[i][0].sat_deficit_z) < ZERO)
                        ksat[i] = 0.0;

                } /* end msr_sat_transfer_flag */

                // area sum (patch fam without skipped patches)
                area_sum_sat += zone[0].patch_families[pf][0].patches[i][0].area;

                // patch count (without skipped patches)
                p_ct_incl_sat += 1;

                // percent of depth that is root zone
                if (zone[0].patch_families[pf][0].patches[i][0].sat_deficit_z > ZERO)
                {
                    rz_z_pct[i] = min(1.0, zone[0].patch_families[pf][0].patches[i][0].rootzone.depth / zone[0].patch_families[pf][0].patches[i][0].sat_deficit_z);
                }
                else
                {
                    rz_z_pct[i] = 1.0;
                }
                // unsat depth pct
                un_z_pct[i] = 1 - rz_z_pct[i];

            }
            else
            {
                // sharing coefs are 0, don't include this patch in this and subsiquent routing loops
                incl_unsat[i] = 0;
                incl_sat[i] = 0;
            }

            if (command_line[0].verbose_flag == -6)
            {
                      //|   ID   | Include Unsat - Sat |  Area  |  RZ storage  | UNSAT storage |   Satdef   | RZ FieldCap | RZ z pct | UNSAT z pct |
                printf("| %4d |  %12d | %3d | %6.4f | %2.12f | %2.12f | %2.12f | %2.12f | %2.12f | %8f | %11f |\n",
                       zone[0].patch_families[pf][0].patches[i][0].ID,
                       incl_unsat[i],
                       incl_sat[i],
                       zone[0].patch_families[pf][0].patches[i][0].area,
                       zone[0].patch_families[pf][0].patches[i][0].rz_storage,
                       zone[0].patch_families[pf][0].patches[i][0].unsat_storage,
                       wet_unsat[i],
                       zone[0].patch_families[pf][0].patches[i][0].sat_deficit,
                       zone[0].patch_families[pf][0].patches[i][0].rootzone.field_capacity,
                       rz_z_pct[i],
                       un_z_pct[i]);
            }

        } // end loop 1

        // Get mean wetness - vol water/(total patch family) area - units are meters depth
        if (area_sum_unsat > ZERO) {
            wet_mean_unsat /= area_sum_unsat;
        }
        else {
            wet_mean_unsat = 0.0;
        }
        if (area_sum_sat > ZERO) {
            wet_mean_sat /= area_sum_sat;
        }
        else {
            wet_mean_sat = 0.0;
        }

        if (command_line[0].verbose_flag == -6)
        {
            printf("| Mean wetness (z/satdef) | UNSAT: %f | SAT: %f |\n", wet_mean_unsat, wet_mean_sat);
            printf("|| Losing ( > mean) Patches ||\n");
            printf("|  ID  | Include Unsat |   Area   | Est.Loses (m3) |\n");
        }

        /*--------------------------------------------------------------*/
        /*  loop 2, loop through losing (>mean) patches                 */
        /*--------------------------------------------------------------*/

        for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam; i++)
        {
            // if - included and rz + unsat is > mean (losers)
            if ( incl_unsat[i] > 0 && (wet_unsat[i] - wet_mean_unsat) > zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].routing_threshold)
            {
                dL[i] = (wet_unsat[i] - wet_mean_unsat) * zone[0].patch_families[pf][0].patches[i][0].area *
                zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].sh_l * zone[0].patch_families[pf][0].patches[i][0].sat_deficit;
                dL_act += dL[i];
                dL_pot += (wet_unsat[i] - wet_mean_unsat) * zone[0].patch_families[pf][0].patches[i][0].area * zone[0].patch_families[pf][0].patches[i][0].sat_deficit;
            }
            else if (incl_unsat[i] > 0 && -(wet_unsat[i] - wet_mean_unsat) > zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].routing_threshold)
            {
                // is a gaining patch
                incl_unsat[i] = 2;
                dL[i] = 0;
            }
            else
            {
                dL[i] = 0;
            }
            // sat losers
            dL_sat[i] = 0;
            if (zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].msr_sat_transfer_flag > 0)
            {
                if (incl_sat[i] > 0 && zone[0].patch_families[pf][0].patches[i][0].sat_deficit - wet_mean_sat < zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].routing_threshold)
                {
                    dL_sat[i] = (wet_mean_sat - zone[0].patch_families[pf][0].patches[i][0].sat_deficit) * zone[0].patch_families[pf][0].patches[i][0].area * ksat[i];
                    dL_sat_act += dL_sat[i];
                    dL_sat_pot += (wet_mean_sat - zone[0].patch_families[pf][0].patches[i][0].sat_deficit) * zone[0].patch_families[pf][0].patches[i][0].area;
                }
            }


            if (command_line[0].verbose_flag == -6)
            {
                printf("| %4d |  %12d | %6.4f | %2.12f |\n",
                       zone[0].patch_families[pf][0].patches[i][0].ID,
                       incl_unsat[i],
                       zone[0].patch_families[pf][0].patches[i][0].area,
                       dL[i]);
            }

        } // end loop 2

        if (command_line[0].verbose_flag == -6)
        {
            printf("| Total Estimated Losses | Actual: %f | Potential: %f |\n", dL_act, dL_pot);
            printf("|| Gaining ( < mean) Patches ||\n");
            printf("|  ID  | Include Unsat |   Area   |   Gains (m3)   |    RZ Gains    |  UNSAT Gains   |\n");
        }

        /*--------------------------------------------------------------*/
        /*  loop 3, loop through gaining (<mean) patches              	*/
        /*--------------------------------------------------------------*/

        for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam; i++)
        {
            // rz + unsat < mean wetness (gainers)
            if (incl_unsat[i] == 2 && dL_pot > ZERO)
            {
                dG[i] = (wet_mean_unsat - wet_unsat[i]) * zone[0].patch_families[pf][0].patches[i][0].area * (dL_act / dL_pot) *
                    zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].sh_g * rz_z_pct[i] * zone[0].patch_families[pf][0].patches[i][0].sat_deficit;

                dG_pot += (wet_mean_unsat - wet_unsat[i]) * zone[0].patch_families[pf][0].patches[i][0].area * zone[0].patch_families[pf][0].patches[i][0].sat_deficit;

                // Division of gaining water (dG) between rz & unsat
                // rz gain
                rz_trans = min((dG[i] / zone[0].patch_families[pf][0].patches[i][0].area),
                               (zone[0].patch_families[pf][0].patches[i][0].rootzone.field_capacity -
                                zone[0].patch_families[pf][0].patches[i][0].rz_storage));
                // if (fabs(rz_trans) < ZERO) {
                //     rz_trans = 0;
                // }
                zone[0].patch_families[pf][0].patches[i][0].rz_transfer = rz_trans;
                zone[0].patch_families[pf][0].patches[i][0].rz_storage += zone[0].patch_families[pf][0].patches[i][0].rz_transfer;

                // unsat gain - dG * unsat depth pct + max of 0 and dG_rz - rz field capacity
                unsat_trans = max(min((dG[i] / zone[0].patch_families[pf][0].patches[i][0].area) -
                                          zone[0].patch_families[pf][0].patches[i][0].rz_transfer,
                                      (zone[0].patch_families[pf][0].patches[i][0].field_capacity -
                                       zone[0].patch_families[pf][0].patches[i][0].unsat_storage)),
                                  0);
                // if (fabs(unsat_trans) < ZERO) {
                //     unsat_trans = 0;
                // }
                zone[0].patch_families[pf][0].patches[i][0].unsat_transfer = unsat_trans;
                zone[0].patch_families[pf][0].patches[i][0].unsat_storage += zone[0].patch_families[pf][0].patches[i][0].unsat_transfer;

                dG_act += (zone[0].patch_families[pf][0].patches[i][0].unsat_transfer + zone[0].patch_families[pf][0].patches[i][0].rz_transfer) *
                          zone[0].patch_families[pf][0].patches[i][0].area;

                area_sum_g += zone[0].patch_families[pf][0].patches[i][0].area;
            }
            else
            {
                dG[i] = 0;
            }
            // sat gainers
            dG_sat[i] = 0; // idk if this is needed, since the actual patch object value is updated above
            if (zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].msr_sat_transfer_flag > 0)
            {
                if (incl_sat[i] > 0 && zone[0].patch_families[pf][0].patches[i][0].sat_deficit - wet_mean_sat > ZERO && dL_sat_pot > ZERO)
                {
                    dG_sat[i] = (zone[0].patch_families[pf][0].patches[i][0].sat_deficit - wet_mean_sat) * zone[0].patch_families[pf][0].patches[i][0].area *
                                (dL_sat_act / dL_sat_pot) * min(ksat[i],1.0);
                    dG_sat_act += dG_sat[i];
                    dG_sat_pot += (zone[0].patch_families[pf][0].patches[i][0].sat_deficit - wet_mean_sat) * zone[0].patch_families[pf][0].patches[i][0].area;
                    // change in sat store ***** revisit this, make sure deficit is being updated correctly, should be in meters of water *****
                    zone[0].patch_families[pf][0].patches[i][0].sat_transfer = dG_sat[i] / zone[0].patch_families[pf][0].patches[i][0].area;
                    zone[0].patch_families[pf][0].patches[i][0].sat_deficit -= zone[0].patch_families[pf][0].patches[i][0].sat_transfer;
                }
            } /* end msr_sat_transfer_flag */

            if (command_line[0].verbose_flag == -6)
            {
                printf("| %4d |  %12d | %6.4f | %2.12f | %2.12f | %2.12f |\n",
                       zone[0].patch_families[pf][0].patches[i][0].ID,
                       incl_unsat[i],
                       zone[0].patch_families[pf][0].patches[i][0].area,
                       dG[i],
                       zone[0].patch_families[pf][0].patches[i][0].rz_transfer,
                       zone[0].patch_families[pf][0].patches[i][0].unsat_transfer);
            }

        }     // end loop 3

        if (command_line[0].verbose_flag == -6)
        {
            printf("| Total Gains | Actual: %f | Potential: %f |\n", dG_act, dG_pot);
            printf("|| Adjusted Losing ( > mean) Patches ||\n");
            printf("|  ID  | Include Unsat |   Area   |  Loses Adjust  |    RZ Loses    |  UNSAT Loses   |\n");
        }

        /*--------------------------------------------------------------*/
        /*	loop 4, loop through and reallocate for losing patches   	*/
        /*--------------------------------------------------------------*/

        // if loss>gain, allocating proportionately based on area*delta
        for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam; i++)
        {
            dL_adj[i] = 0.0;

            if (incl_unsat[i] == 1) //
            {
                // update loss values for gains less than potential, should have no impact if L actual = G actual
                if (dL_act > ZERO)
                {
                    dL_adj[i] = dL[i] - (dL_act - dG_act) * (dL[i] / dL_act);
                }

                // distribute dL_adj between rz and unsat and update stores
                // RZ - removes down to the mean wilting point of the gaining patches
                rz_trans = -1 * min(dL_adj[i] / zone[0].patch_families[pf][0].patches[i][0].area,
                                    zone[0].patch_families[pf][0].patches[i][0].rz_storage -
                                        zone[0].patch_families[pf][0].patches[i][0].wilting_point);
                // if (fabs(rz_trans) < ZERO)
                // {
                //     rz_trans = 0;
                // }
                zone[0].patch_families[pf][0].patches[i][0].rz_transfer = rz_trans;
                zone[0].patch_families[pf][0].patches[i][0].rz_storage += zone[0].patch_families[pf][0].patches[i][0].rz_transfer;

                // Unsat - removes remainder (if any) thar shouldve been taken from root zone
                unsat_trans = -1 * max((dL_adj[i] / zone[0].patch_families[pf][0].patches[i][0].area) + zone[0].patch_families[pf][0].patches[i][0].rz_transfer, 0);


		// don't remove more than is in unsat 
		unmet_L = min(0,zone[0].patch_families[pf][0].patches[i][0].unsat_storage + unsat_trans);

                zone[0].patch_families[pf][0].patches[i][0].unsat_transfer = unsat_trans-unmet_L;
                zone[0].patch_families[pf][0].patches[i][0].unsat_storage += zone[0].patch_families[pf][0].patches[i][0].unsat_transfer;
                zone[0].patch_families[pf][0].patches[i][0].sat_deficit -= unmet_L;
                zone[0].patch_families[pf][0].patches[i][0].sat_transfer += unmet_L;
		

            }
            if (zone[0].patch_families[pf][0].patches[i][0].landuse_defaults[0][0].msr_sat_transfer_flag > 0)
            {
                if (incl_sat[i] > 0 && zone[0].patch_families[pf][0].patches[i][0].sat_deficit - wet_mean_sat < ZERO && dL_sat_act > ZERO)
                {
                    dL_sat_adj[i] = dL_sat[i] - (dL_sat_act - dG_sat_act) * (dL_sat[i] / dL_sat_act);

                    zone[0].patch_families[pf][0].patches[i][0].sat_transfer = -dL_sat_adj[i] / zone[0].patch_families[pf][0].patches[i][0].area;
                    zone[0].patch_families[pf][0].patches[i][0].sat_deficit += zone[0].patch_families[pf][0].patches[i][0].sat_transfer;
                }
            } /* end if msr_sat_transfer_flag */

            if (command_line[0].verbose_flag == -6)
            {
                printf("| %4d |  %12d | %6.4f | %2.12f | %2.12f | %2.12f |\n",
                       zone[0].patch_families[pf][0].patches[i][0].ID,
                       incl_unsat[i],
                       zone[0].patch_families[pf][0].patches[i][0].area,
                       dL_adj[i],
                       zone[0].patch_families[pf][0].patches[i][0].rz_transfer,
                       zone[0].patch_families[pf][0].patches[i][0].unsat_transfer);
            }

        }     // end loop 4

        /*--------------------------------------------------------------*/
        /*	loop 5, solutes follow the water (see PROGRAMMER NOTES)     */
        /*--------------------------------------------------------------*/
        if (command_line[0].grow_flag > 0)
        {
            double rel[p_ct][4];
            double pool[4] = {0.0, 0.0, 0.0, 0.0};
            double gain_sum = 0.0;
            int k, any_rel = 0;

            for (i = 0; i < p_ct; i++)
            {
                struct patch_object *p = zone[0].patch_families[pf][0].patches[i];
                double q_u = max(0.0, -(p[0].rz_transfer + p[0].unsat_transfer));
                double q_s = max(0.0, -p[0].sat_transfer);
                double *store[4] = {&p[0].soil_ns.nitrate, &p[0].soil_ns.sminn, &p[0].soil_ns.DON, &p[0].soil_cs.DOC};
                double decay[4] = {p[0].soil_defaults[0][0].N_decay_rate, p[0].soil_defaults[0][0].N_decay_rate,
                                   p[0].soil_defaults[0][0].DOM_decay_rate, p[0].soil_defaults[0][0].DOM_decay_rate};
                double adsorb[4] = {p[0].soil_defaults[0][0].NO3_adsorption_rate, p[0].soil_defaults[0][0].NH4_adsorption_rate,
                                    p[0].soil_defaults[0][0].DON_adsorption_rate, p[0].soil_defaults[0][0].DOC_adsorption_rate};

                gain_sum += (max(0.0, p[0].rz_transfer + p[0].unsat_transfer) + max(0.0, p[0].sat_transfer)) * p[0].area;

                for (k = 0; k < 4; k++)
                {
                    rel[i][k] = 0.0;
                    if (p[0].landuse_defaults[0][0].msr_solute_transfer_flag < 1) continue;
                    if (q_u > ZERO && pre_sd[i] > ZERO && pre_w[i] > ZERO)
                        rel[i][k] = compute_N_leached(command_line[0].verbose_flag, *store[k], q_u * pre_sd[i] / pre_w[i],
                            0.0, pre_sd[i], p[0].m, 0.0,
                            p[0].soil_defaults[0][0].porosity_0, p[0].soil_defaults[0][0].porosity_decay, decay[k],
                            p[0].soil_defaults[0][0].active_zone_z, p[0].soil_defaults[0][0].soil_depth, adsorb[k],
                            p[0].transmissivity_profile);
                    if (q_s > ZERO)
                        rel[i][k] += compute_N_leached(command_line[0].verbose_flag, *store[k] - rel[i][k], q_s,
                            max(pre_sd[i], 0.0), p[0].soil_defaults[0][0].soil_water_cap, p[0].m, 0.0,
                            p[0].soil_defaults[0][0].porosity_0, p[0].soil_defaults[0][0].porosity_decay, decay[k],
                            p[0].soil_defaults[0][0].active_zone_z, p[0].soil_defaults[0][0].soil_depth, adsorb[k],
                            p[0].transmissivity_profile);
                    rel[i][k] = max(0.0, min(rel[i][k], *store[k]));
                    if (rel[i][k] > 0.0) any_rel = 1;
                }
            }

            if (any_rel && gain_sum > ZERO)
            {
                for (i = 0; i < p_ct; i++)
                {
                    struct patch_object *p = zone[0].patch_families[pf][0].patches[i];
                    double *store[4] = {&p[0].soil_ns.nitrate, &p[0].soil_ns.sminn, &p[0].soil_ns.DON, &p[0].soil_cs.DOC};
                    double *diag[4] = {&p[0].fam_NO3_transfer, &p[0].fam_NH4_transfer, &p[0].fam_DON_transfer, &p[0].fam_DOC_transfer};
                    for (k = 0; k < 4; k++)
                    {
                        *store[k] -= rel[i][k];
                        *diag[k] -= rel[i][k];
                        pool[k] += rel[i][k] * p[0].area;
                    }
                }
                for (i = 0; i < p_ct; i++)
                {
                    struct patch_object *p = zone[0].patch_families[pf][0].patches[i];
                    double share = (max(0.0, p[0].rz_transfer + p[0].unsat_transfer) + max(0.0, p[0].sat_transfer)) * p[0].area / gain_sum;
                    double *store[4] = {&p[0].soil_ns.nitrate, &p[0].soil_ns.sminn, &p[0].soil_ns.DON, &p[0].soil_cs.DOC};
                    double *diag[4] = {&p[0].fam_NO3_transfer, &p[0].fam_NH4_transfer, &p[0].fam_DON_transfer, &p[0].fam_DOC_transfer};
                    if (share <= 0.0) continue;
                    for (k = 0; k < 4; k++)
                    {
                        *store[k] += pool[k] * share / p[0].area;
                        *diag[k] += pool[k] * share / p[0].area;
                    }
                }
            }
        }

        /*--------------------------------------------------------------*/
        /*	Testing -_-                                              	*/
        /*--------------------------------------------------------------*/
        double rz_unsat_transfer_sum;   // vol
        double sat_transfer_sum;        // vol
        rz_unsat_transfer_sum = 0;
        sat_transfer_sum = 0;

        for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam ; i++)
        {
            rz_unsat_transfer_sum += (zone[0].patch_families[pf][0].patches[i][0].rz_transfer + zone[0].patch_families[pf][0].patches[i][0].unsat_transfer) *
                zone[0].patch_families[pf][0].patches[i][0].area;

            sat_transfer_sum += zone[0].patch_families[pf][0].patches[i][0].sat_transfer * zone[0].patch_families[pf][0].patches[i][0].area;
        }



        if (fabs(rz_unsat_transfer_sum + sat_transfer_sum) > ZERO)
        {
            printf("\n===== Transfer Balance Error =====\nroot + unsat transfer sum = %f\n", rz_unsat_transfer_sum);
            printf("rz transfer     unsat transfer\n");
            for (i = 0; i < zone[0].patch_families[pf][0].num_patches_in_fam ; i++)
            {
                printf("%f          %f\n",
                    zone[0].patch_families[pf][0].patches[i][0].rz_transfer,
                    zone[0].patch_families[pf][0].patches[i][0].unsat_transfer
                    //(zone[0].patch_families[pf][0].patches[i][0].rz_transfer + zone[0].patch_families[pf][0].patches[i][0].unsat_transfer) *
                    //zone[0].patch_families[pf][0].patches[i][0].area,
                    //zone[0].patch_families[pf][0].patches[i][0].unsat_transfer
                    );
            }
            printf("==============================\n");
        }

    } // end patch family loop

    /* Cleanup note: selected patch-family routing scratch locals are retained for diagnostics and intentionally unused. */
    (void)p_ct_incl_sat;
    (void)p_ct_incl_unsat;
    (void)wp_mean;
    (void)area_sum_g;
    (void)dG_sat_pot;

    return;
}
