/*--------------------------------------------------------------*/
/* 								*/
/*								*/
/*	allocate_annual_growth				*/
/*								*/
/*	NAME							*/
/*		allocate_annual_growth			*/
/*								*/
/*	SYNOPSIS						*/
/*	int allocate_annual_growth( int , int, double, double,	*/
/*			    struct cdayflux_struct *,  		*/
/*			    struct cstate_struct *,		*/
/*			    struct ndayflux_struct *,	 	*/
/*			    struct nstate_struct *, 		*/
/*			    struct ndayflux_patch_struct *, 	*/
/*			    struct epconst_struct)		*/
/*								*/
/*	returns:						*/
/*								*/
/*	OPTIONS							*/
/*								*/
/*	DESCRIPTION						*/
/*		calculates daily C and N allocations		*/
/*								*/
/*								*/
/*	PROGRAMMER NOTES					*/
/*								*/
/*	Dec 2026: the N a resprout puts into the stratum (its	*/
/*	set pools less the N they replace, times cover) is taken*/
/*	from soil sminn, then nitrate, then litr1n. If all of	*/
/*	those run out the rest is still created; a warning is	*/
/*	printed. The C it puts in has no source in the patch, so*/
/*	it is counted as an input: cdf_patch->resprout_c.	*/
/*								*/
/*              modified from Peter Thornton (1998)             */
/*                      dynamic - 1d-bgc ver4.0                 */
/*--------------------------------------------------------------*/
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "rhessys.h"
#include "phys_constants.h"

int allocate_annual_growth(				int id,
							int default_ID,
							int vmort_flag,
							double cover_fraction,
						   struct epvar_struct *epv,
						   struct cdayflux_struct *cdf,
						   struct cstate_struct *cs,
						   struct ndayflux_struct *ndf,
						   struct nstate_struct *ns,
						   struct cdayflux_patch_struct *cdf_patch,
						   struct ndayflux_patch_struct *ndf_patch,
						   struct litter_c_object *cs_litr,
						   struct litter_n_object *ns_litr,
						   struct soil_n_object *ns_soil,
						   struct epconst_struct epc,
						   struct command_line_object *command_line)
{
    /* Unused parameters retained for interface compatibility: default_ID, command_line. */
    (void)default_ID;
    (void)command_line;
	/*------------------------------------------------------*/
	/*	Local function declarations.						*/
	/*------------------------------------------------------*/

	void	update_mortality(
		struct epconst_struct,
		struct cstate_struct *,
		struct cdayflux_struct *,
		struct cdayflux_patch_struct *,
		struct nstate_struct *,
		struct ndayflux_struct *,
		struct ndayflux_patch_struct *,
		struct litter_c_object *,
		struct litter_n_object *,
		int,
		struct mortality_struct);

	
	/*------------------------------------------------------*/
	/*	Local Variable Definition. 							*/
	/*------------------------------------------------------*/
	/* Cleanup note: removed unused locals delta_* wood totals and temporary leaf/stem tracking terms. */
	
	int ok=1;
	int resprouted = 0;
	double resprout_n0 = 0.0;
	double resprout_c0 = 0.0;
	double resprout_need, resprout_take;
	double storage_transfer_prop;
	double cnl, cnlw, cndw, cnfr, mean_cn;
	double fcroot, flive, fdead, fleaf, froot, fwood;
	double rem_excess_carbon, excess_carbon, excess_nitrogen;
	double unmetn, carbohydrate_transfer_n, excess_n, avg_cn;
	double excess_lai;
	double total_store, ratio, total_above_biomass,total_biomass, carbohydrate_transfer;
	struct mortality_struct mort;


	fcroot = epc.alloc_crootc_stemc;
	flive = epc.alloc_livewoodc_woodc;
	fdead = (1-flive);
	cnl = epc.leaf_cn;
	cnfr = epc.froot_cn;
	cnlw = epc.livewood_cn;
	cndw = epc.deadwood_cn;
        excess_carbon = 0.0;

	/*--------------------------------------------------------------*/
	/* carbon store transfers */
	/* Move store material into transfer compartments on the annual
	allocation day. This is a special case, where a flux is assessed in
	the state_variable update routine.  This is required to have the
	allocation of excess C and N show up as new growth in the next growing
	season, instead of two growing seasons from now. */




	/*--------------------------------------------------------------*/
	/*	check to make sure LAI is not greater than user specified */
	/*	max lai (note LAI here does NOT take into account sunlit */
	
	/*	get to be slightly higher than specified max LAI */
	/*	carbon in excess of that required for max LAI */
	/*	is re-allocated to stemwood; for grasses it is allocated to roots */
	/*--------------------------------------------------------------*/
   	excess_lai = (cs->leafc + cs->leafc_store + cs->leafc_transfer) * epc.proj_sla - epc.max_lai;
 	if ( excess_lai > ZERO) {
 
                excess_carbon = excess_lai / epc.proj_sla;
 		rem_excess_carbon = excess_carbon;
 		if (epc.veg_type == TREE) {
 			/* remove excess carbon from storage, transfer and then leaf carbon until gone */
 			if (cs->leafc_store > excess_carbon) {
                 		cs->leafc_store -= rem_excess_carbon;
                 		ns->leafn_store -= rem_excess_carbon / epc.leaf_cn;
 				}
 			else {
 				rem_excess_carbon -= cs->leafc_store;
 				cs->leafc_store = 0.0;
 				ns->leafn_store = 0.0;
 				if (cs->leafc_transfer > rem_excess_carbon) {
 					cs->leafc_transfer -= rem_excess_carbon;
                 			ns->leafn_transfer -= rem_excess_carbon / epc.leaf_cn;
 					}
 				else {
 					rem_excess_carbon -= cs->leafc_transfer;
 					cs->leafc_transfer = 0.0;
 					ns->leafn_transfer = 0.0;
 					cs->leafc -= rem_excess_carbon;
                 			ns->leafn -= rem_excess_carbon / epc.leaf_cn;
 					}
 			}

			cs->cpool += excess_carbon;
			ns->npool += excess_carbon / epc.leaf_cn;

			/* 
                 	cs->deadstemc_store += (1-epc.alloc_livewoodc_woodc)*excess_carbon;
                 	cs->livestemc_store+= epc.alloc_livewoodc_woodc*excess_carbon;
                 	ns->deadstemn_store += (1-epc.alloc_livewoodc_woodc)*excess_carbon / epc.deadwood_cn;
                 	ns->livestemn_store += epc.alloc_livewoodc_woodc*excess_carbon / epc.livewood_cn;
 			excess_nitrogen = excess_carbon / epc.leaf_cn -
 			   (1-epc.alloc_livewoodc_woodc)*excess_carbon / epc.deadwood_cn -
 			    epc.alloc_livewoodc_woodc*excess_carbon / epc.livewood_cn;
 			ns->npool += excess_nitrogen;
			*/
 		}
 		else {
 			/* remove excess carbon from storage, transfer and then leaf carbon until gone */
 			if (cs->leafc_store > excess_carbon) {
                 		cs->leafc_store -= rem_excess_carbon;
                 		ns->leafn_store -= rem_excess_carbon / epc.leaf_cn;
 				}
 			else {
 				rem_excess_carbon -= cs->leafc_store;
 				cs->leafc_store = 0.0;
 				ns->leafn_store = 0.0;
 				if (cs->leafc_transfer > rem_excess_carbon) {
 					cs->leafc_transfer -= rem_excess_carbon;
                 			ns->leafn_transfer -= rem_excess_carbon / epc.leaf_cn;
 					}
 				else {
 					rem_excess_carbon -= cs->leafc_transfer;
 					cs->leafc_transfer = 0.0;
 					ns->leafn_transfer = 0.0;
 					cs->leafc -= rem_excess_carbon;
                 			ns->leafn -= rem_excess_carbon / epc.leaf_cn;
 					}
 			}
			cs->frootc_store += excess_carbon;
			ns->frootn_store += excess_carbon / epc.froot_cn;
			excess_nitrogen = excess_carbon/epc.leaf_cn - excess_carbon/epc.froot_cn;
			ns->npool += excess_nitrogen;

 		}
         }

	total_store =  cs->cpool;
	if (epc.veg_type == TREE){
			total_biomass =  (cs->leafc + cs->frootc + cs->live_stemc + cs->live_crootc  + cs->dead_stemc + cs->dead_crootc);}
		else {
			total_biomass =  (cs->leafc + cs->frootc + cs->cpool );}

	/* Changed to just be live C */
	/*total_above_biomass =  cs->leafc+cs->dead_stemc+cs->live_stemc;*/
	total_above_biomass =  cs->leafc+cs->live_stemc;
	
	if (total_biomass > ZERO)
		ratio = (total_store/total_biomass);
	else
		ratio = 1.0;


         if ((epc.max_storage_percent > ZERO) && (ratio < epc.max_storage_percent))
		storage_transfer_prop = epc.storage_transfer_prop;
        else
               storage_transfer_prop = 1.0;

	storage_transfer_prop = min(storage_transfer_prop,1.0);


	/*--------------------------------------------------------------*/
	/* 	carbohydrate starvation mortality 			*/
	/*--------------------------------------------------------------*/

	/* cs->mortality_fract = 0.0;*/


	if (((total_store < epc.cpool_mort_fract*total_biomass) || (cs->cpool < ZERO))  && (cs->age > epc.mort_start_age) && (vmort_flag == 1)) {
		printf("\n drought stress mortality for %d", id);

		if (epc.cpool_mort_fract*total_biomass > ZERO)
			excess_carbon = 1.0 - total_store/(epc.cpool_mort_fract*total_biomass);
		else
			excess_carbon = 1.0;

		excess_carbon = max(excess_carbon,0);
		excess_carbon = min(1.0,excess_carbon);
		cs->mortality_fract += excess_carbon;
		mort.mort_cpool = excess_carbon;
		mort.mort_leafc = excess_carbon;
		mort.mort_deadleafc = excess_carbon;
		mort.mort_livestemc = excess_carbon;
		mort.mort_deadstemc = excess_carbon;
		mort.mort_livecrootc = excess_carbon;
		mort.mort_deadcrootc = excess_carbon;
		mort.mort_frootc = excess_carbon;					
		update_mortality(epc,
						 cs, cdf, cdf_patch,
						 ns, ndf, ndf_patch, 
						 cs_litr, ns_litr, 1,
						 mort);	

		/*
		cs->stem_density = (cs->stem_density - cs->stem_density*excess_carbon);
		cs->stem_density = max(cs->stem_density, 0.01);  */
	}
		

	if (( vmort_flag == 0) && (cs->cpool < ZERO) && (total_biomass > ZERO) && (-cs->cpool >  total_biomass) ) {
		excess_carbon = 1.0;
		cs->mortality_fract += excess_carbon;
                mort.mort_cpool = excess_carbon;
                mort.mort_leafc = excess_carbon;
                mort.mort_deadleafc = excess_carbon;
                mort.mort_livestemc = excess_carbon;
                mort.mort_deadstemc = excess_carbon;
                mort.mort_livecrootc = excess_carbon;
                mort.mort_deadcrootc = excess_carbon;
                mort.mort_frootc = excess_carbon;
                update_mortality(epc,
                                                 cs, cdf, cdf_patch,
                                                 ns, ndf, ndf_patch,
                                                 cs_litr, ns_litr, 1,
                                                 mort);
		}



	
	/*--------------------------------------------------------------*/
	/*	respiration thinning			*/
	/*	now substituting carbon hydrat storage mortality 		*/
	/*--------------------------------------------------------------*/
/*
	if ((vmort_flag == 1) && ((cs->leafc_store+cs->leafc) < epc.min_percent_leafg*epv->prev_leafcalloc) ) {

		plantc =  (cs->live_crootc
			+ cs->live_stemc + cs->dead_crootc
			+ cs->dead_stemc + cs->livecrootc_store
			+ cs->livestemc_store + cs->deadcrootc_store
			+ cs->deadstemc_store
			+ cs->livecrootc_transfer
			+ cs->livestemc_transfer
			+ cs->deadcrootc_transfer
			+ cs->deadstemc_transfer
			+ cs->leafc + cs->leafc_transfer + cs->leafc_store
			+ cs->frootc + cs->frootc_transfer + cs->frootc_store);

		leafc =	 cs->leafc;
		stemc = 
			 cs->live_stemc 
			+ cs->dead_stemc ;
		
		if (leafc/stemc > 0.6)
			excess_leaf_carbon = stemc*(leafc/stemc - 0.6); 
		else
			excess_leaf_carbon = 0.0;

		excess_leaf_carbon = min(cs->leafc, excess_leaf_carbon);
		excess_leaf_carbon = max(0.0, excess_leaf_carbon);
		excess_leaf_carbon = min(-1.0*cs->cpool, excess_leaf_carbon);

		excess_carbon = min(1.0, -1.0*cs->cpool/plantc - excess_leaf_carbon);

		cs->leafc -= excess_leaf_carbon;
		ns->leafn -= excess_leaf_carbon/epc.leaf_cn;

		cs->cpool += excess_leaf_carbon;
		ns->npool += excess_leaf_carbon/epc.leaf_cn;

		update_mortality(epc,
			cs, cdf, cdf_patch,
			ns, ndf, ndf_patch, 
			cs_litr, ns_litr, cover_fraction, excess_carbon);
		}
*/




	/*--------------------------------------------------------------*/
	/*  we include a delay on storage output so that the
		veg does not die in a bad year -esp. for Grasses	*/
	/*--------------------------------------------------------------*/
	cdf->storage_transfer_prop = storage_transfer_prop;
	cdf->leafc_store_to_leafc_transfer = cs->leafc_store * storage_transfer_prop;
	cs->cpool += cs->leafc_store * (1.0-storage_transfer_prop);
	cs->leafc_store = 0.0;

	cdf->frootc_store_to_frootc_transfer=cs->frootc_store* storage_transfer_prop;
	cs->cpool += cs->frootc_store * (1.0-storage_transfer_prop);
	cs->frootc_store = 0.0;
	cdf->gresp_store_to_gresp_transfer = cs->gresp_store * storage_transfer_prop;
	cs->cpool += cs->gresp_store * (1.0-storage_transfer_prop);
	cs->gresp_store = 0.0;
	if (epc.veg_type == TREE){
		cdf->livestemc_store_to_livestemc_transfer = cs->livestemc_store
			* storage_transfer_prop;
		cs->cpool += cs->livestemc_store * (1.0-storage_transfer_prop);
		cs->livestemc_store = 0.0;
		cdf->deadstemc_store_to_deadstemc_transfer = cs->deadstemc_store
			* storage_transfer_prop;
		cs->cpool += cs->deadstemc_store * (1.0-storage_transfer_prop);
		cs->deadstemc_store = 0.0;
		cdf->livecrootc_store_to_livecrootc_transfer = cs->livecrootc_store
			* storage_transfer_prop;
		cs->cpool += cs->livecrootc_store * (1.0-storage_transfer_prop);
		cs->livecrootc_store = 0.0;
		cdf->deadcrootc_store_to_deadcrootc_transfer = cs->deadcrootc_store
			* storage_transfer_prop;
		cs->cpool += cs->deadcrootc_store * (1.0-storage_transfer_prop);
		cs->deadcrootc_store = 0.0;
	}

	/* nitrogen transfers */
	/* for grasses, we include a delay on storage output so that the
	grasses do not die in a bad year				*/

	ndf->leafn_store_to_leafn_transfer = ns->leafn_store * storage_transfer_prop;
	ns->npool += ns->leafn_store * (1.0-storage_transfer_prop);
	ns->leafn_store = 0.0;
	ndf->frootn_store_to_frootn_transfer=ns->frootn_store* storage_transfer_prop;
	ns->npool += ns->frootn_store * (1.0-storage_transfer_prop);
	ns->frootn_store = 0.0;
	if (epc.veg_type == TREE){
		ndf->livestemn_store_to_livestemn_transfer = ns->livestemn_store
			* storage_transfer_prop;
		ns->npool += ns->livestemn_store * (1.0-storage_transfer_prop);
		ns->livestemn_store = 0.0;
		ndf->deadstemn_store_to_deadstemn_transfer = ns->deadstemn_store
			* storage_transfer_prop;
		ns->npool += ns->deadstemn_store * (1.0-storage_transfer_prop);
		ns->deadstemn_store = 0.0;
		ndf->livecrootn_store_to_livecrootn_transfer = ns->livecrootn_store
			* storage_transfer_prop;
		ns->npool += ns->livecrootn_store * (1.0-storage_transfer_prop);
		ns->livecrootn_store = 0.0;
		ndf->deadcrootn_store_to_deadcrootn_transfer = ns->deadcrootn_store
			* storage_transfer_prop;
		ns->npool += ns->deadcrootn_store * (1.0-storage_transfer_prop);
		ns->deadcrootn_store = 0.0;
	}
	
	
	/*--------------------------------------------------------------*/
	/* use carbohydrates if stressed				*/
	/*--------------------------------------------------------------*/
	
	if (total_above_biomass > ZERO)
		 excess_carbon = cdf->leafc_store_to_leafc_transfer - epc.min_percent_leafg*cs->leafc*epc.leaf_turnover;  
		 /* excess_carbon = cdf->leafc_store_to_leafc_transfer - epc.min_percent_leafg*total_biomass;  */
	else
		excess_carbon = 0.0;

	if (excess_carbon < -ZERO) {

		carbohydrate_transfer = -1.0*excess_carbon; 


		if (epc.allocation_flag == COMBINED)
			fleaf = exp(-1.0*epc.waring_pa * epv->proj_lai);
		else
			fleaf = exp(-1.0*epc.dickenson_pa * epv->proj_lai);
		fleaf = min(fleaf, 1.0);
		fleaf = max(fleaf, 0.3);

		if (epc.veg_type==TREE) {
			froot = 0.5*(1-fleaf);
			fwood = 0.5*(1-fleaf);
		}
		else {
			fwood = 0;
			froot = (1-fleaf);
		}

		
		if (epc.veg_type == TREE){
		mean_cn = 1.0 / (fleaf / cnl + froot / cnfr + flive * fwood / cnlw + fwood * fdead / cndw);
		}
		else{
	   	mean_cn = 1.0 / (fleaf / cnl + froot / cnfr);
		}

		carbohydrate_transfer = (carbohydrate_transfer/fleaf)* (1+ epc.gr_perc);

		carbohydrate_transfer = min(0.8*cs->cpool, carbohydrate_transfer);		
		carbohydrate_transfer = max(carbohydrate_transfer, 0.0);

		if (mean_cn > ZERO)
			carbohydrate_transfer_n = carbohydrate_transfer/mean_cn;
		else	
			carbohydrate_transfer_n = 0.0;
		if (carbohydrate_transfer > ZERO) {
		unmetn = carbohydrate_transfer_n - ns->npool;
		unmetn = max(unmetn, 0.0);
		}
		else unmetn=0.0;

		if ((unmetn > ns->retransn) && (unmetn > 0))   {
			ndf->retransn_to_npool += ns->retransn;
			carbohydrate_transfer = (ns->npool+ndf->retransn_to_npool)*mean_cn;
			}
			else {
			ndf->retransn_to_npool += unmetn;
			}	
				
		cdf->leafc_store_to_leafc_transfer += carbohydrate_transfer * fleaf;
		cdf->frootc_store_to_frootc_transfer += carbohydrate_transfer * froot;
		ndf->leafn_store_to_leafn_transfer += (carbohydrate_transfer * fleaf) / cnl;
		ndf->frootn_store_to_frootn_transfer += (carbohydrate_transfer * froot) / cnfr ;
			
		if (epc.veg_type == TREE){
			cdf->livestemc_store_to_livestemc_transfer += carbohydrate_transfer * fwood * (1.0-fcroot) * flive;
			cdf->livecrootc_store_to_livecrootc_transfer += carbohydrate_transfer * fwood * fcroot * flive;
			cdf->deadstemc_store_to_deadstemc_transfer += carbohydrate_transfer * fwood * (1.0-fcroot) * fdead;
			cdf->deadcrootc_store_to_deadcrootc_transfer += carbohydrate_transfer * fwood * fcroot * fdead;
			ndf->livestemn_store_to_livestemn_transfer += (carbohydrate_transfer * fwood * (1.0-fcroot) * flive) / cnlw;
			ndf->livecrootn_store_to_livecrootn_transfer += (carbohydrate_transfer * fwood * fcroot * flive) / cnlw;
			ndf->deadstemn_store_to_deadstemn_transfer += (carbohydrate_transfer * fwood * (1.0-fcroot) * fdead) / cndw;
			ndf->deadcrootn_store_to_deadcrootn_transfer += (carbohydrate_transfer * fwood * fcroot * fdead) / cndw;
		}

		cdf->gresp_store_to_gresp_transfer += carbohydrate_transfer *  epc.gr_perc;


		cs->cpool -= carbohydrate_transfer;
		if (mean_cn > ZERO)
			ns->npool -= carbohydrate_transfer/(1+epc.gr_perc)  /mean_cn;

		cdf->carbohydrate_transfer = carbohydrate_transfer;
		ndf->carbohydrate_transfer = carbohydrate_transfer/(mean_cn)/(1+epc.gr_perc);
	}

	/*--------------------------------------------------------------*/
	/* zero out any temporary maintenance respiration deficit 	*/
	/* this just keeps track of seasonal respiration deficit but can be set to zero without effecting carbon balance */
	/*--------------------------------------------------------------*/
		cs->mr_deficit = 0.0;
	
	/*--------------------------------------------------------------*/
	/* finally if there is really nothing restart with small amount of growth   */
	/*	we allow only a certain amount of resprouting based on 	*/
	/*	a stratum default file parameterization 		*/
	/*--------------------------------------------------------------*/

	if ((cdf->leafc_store_to_leafc_transfer + cs->leafc) <= epc.min_leaf_carbon) {
		if (cs->num_resprout < epc.max_years_resprout) {

		if (epc.veg_type == TREE) {
			resprout_n0 = (ns->npool + ns->retransn + ns->leafn + ns->leafn_store + ns->leafn_transfer
				+ ns->frootn + ns->frootn_store + ns->frootn_transfer
				+ ns->livestemn_store + ns->livestemn_transfer + ns->deadstemn_store + ns->deadstemn_transfer
				+ ns->livecrootn_store + ns->livecrootn_transfer + ns->deadcrootn_store + ns->deadcrootn_transfer
				+ ndf->leafn_store_to_leafn_transfer + ndf->frootn_store_to_frootn_transfer
				+ ndf->livestemn_store_to_livestemn_transfer + ndf->deadstemn_store_to_deadstemn_transfer
				+ ndf->livecrootn_store_to_livecrootn_transfer + ndf->deadcrootn_store_to_deadcrootn_transfer);
		}
		else {
			resprout_n0 = (ns->npool + ns->retransn + ns->leafn + ns->leafn_store + ns->leafn_transfer
				+ ns->frootn + ns->frootn_store + ns->frootn_transfer
				+ ndf->leafn_store_to_leafn_transfer + ndf->frootn_store_to_frootn_transfer);
		}
		if (epc.veg_type == TREE) {
			resprout_c0 = (cs->cpool + cs->leafc + cs->leafc_store + cs->leafc_transfer
				+ cs->frootc + cs->frootc_store + cs->frootc_transfer + cs->gresp_store + cs->gresp_transfer
				+ cs->livestemc_store + cs->livestemc_transfer + cs->deadstemc_store + cs->deadstemc_transfer
				+ cs->livecrootc_store + cs->livecrootc_transfer + cs->deadcrootc_store + cs->deadcrootc_transfer
				+ cdf->leafc_store_to_leafc_transfer + cdf->frootc_store_to_frootc_transfer + cdf->gresp_store_to_gresp_transfer
				+ cdf->livestemc_store_to_livestemc_transfer + cdf->deadstemc_store_to_deadstemc_transfer
				+ cdf->livecrootc_store_to_livecrootc_transfer + cdf->deadcrootc_store_to_deadcrootc_transfer);
		}
		else {
			resprout_c0 = (cs->cpool + cs->leafc + cs->leafc_store + cs->leafc_transfer
				+ cs->frootc + cs->frootc_store + cs->frootc_transfer + cs->gresp_store + cs->gresp_transfer
				+ cdf->leafc_store_to_leafc_transfer + cdf->frootc_store_to_frootc_transfer + cdf->gresp_store_to_gresp_transfer);
		}
		resprouted = 1;

		printf("Resprouting stratum %d\n", id);

		/*cs->stem_density = epc.resprout_stem_density;*/
		cs->mortality_fract = 1.0;
		cs->num_resprout += 1;
		cs->age = 0.0;
		cs->cpool = epc.resprout_leaf_carbon;
		ns->npool = cs->cpool/epc.leaf_cn;
		cs->leafc_store = epc.resprout_leaf_carbon;
		cs->frootc_store = cs->leafc_store * epc.alloc_frootc_leafc;
		cdf->leafc_store_to_leafc_transfer = cs->leafc_store;
		cdf->frootc_store_to_frootc_transfer = cs->frootc_store;
		ns->leafn_store = cs->leafc_store / epc.leaf_cn;
		ns->frootn_store = cs->frootc_store / epc.froot_cn;
		ndf->leafn_store_to_leafn_transfer = ns->leafn_store;
		ndf->frootn_store_to_frootn_transfer = ns->frootn_store;

		cdf->gresp_store_to_gresp_transfer = (cdf->leafc_store_to_leafc_transfer + 
						cdf->frootc_store_to_frootc_transfer)	;
		cs->leafc_transfer = 0.0;
		cs->leafc = 0.0;
		cs->frootc_transfer = 0.0;
		cs->frootc = 0.0;
		cs->leafc_age1 = 0.0;
		cs->leafc_age2 = 0.0;
		ns->leafn_transfer = 0.0;
		ns->frootn_transfer = 0.0;
		ns->leafn = 0.0;
		ns->frootn = 0.0;
		cs->gresp_transfer = 0.0;

		epv->prev_leafcalloc = epc.resprout_leaf_carbon;

		if (epc.veg_type == TREE) {
			cs->livecrootc_store = epc.resprout_leaf_carbon * epc.alloc_stemc_leafc * epc.alloc_crootc_stemc * epc.alloc_livewoodc_woodc;
			ns->livecrootn_store = cs->livecrootc_store / epc.livewood_cn;
			cdf->livecrootc_store_to_livecrootc_transfer = cs->livecrootc_store;
			ndf->livecrootn_store_to_livecrootn_transfer = ns->livecrootn_store;

			cs->livestemc_store = epc.resprout_leaf_carbon * epc.alloc_stemc_leafc* epc.alloc_livewoodc_woodc;;
			ns->livestemn_store = cs->livestemc_store / epc.livewood_cn;
			cdf->livestemc_store_to_livestemc_transfer = cs->livestemc_store;
			ndf->livestemn_store_to_livestemn_transfer = ns->livestemn_store;

			cs->deadcrootc_store = cs->livecrootc_store* (1-epc.alloc_livewoodc_woodc);
			ns->deadcrootn_store = cs->deadcrootc_store / epc.deadwood_cn;
			cdf->deadcrootc_store_to_deadcrootc_transfer = cs->deadcrootc_store;
			ndf->deadcrootn_store_to_deadcrootn_transfer = ns->deadcrootn_store;

			cs->deadstemc_store = cs->livestemc_store * (1-epc.alloc_livewoodc_woodc);
			ns->deadstemn_store = cs->deadstemc_store / epc.deadwood_cn;
			cdf->deadstemc_store_to_deadstemc_transfer = cs->deadstemc_store;
			ndf->deadstemn_store_to_deadstemn_transfer = ns->deadstemn_store;

			cdf->gresp_store_to_gresp_transfer += 
				(cdf->livestemc_store_to_livestemc_transfer +
				cdf->deadstemc_store_to_deadstemc_transfer +
				cdf->livecrootc_store_to_livecrootc_transfer +
				cdf->deadcrootc_store_to_deadcrootc_transfer);
				
			
		} /* end if TREE */
			
		} /* end if resprout */
	} /* end if less than min_leaf_carbon */
	else  {
		 // cs->num_resprout = max(cs->num_resprout-1,0);	
		 cs->age = cs->age + 1.0;
		 cs->leafc_age2 = cs->leafc;
		 cs->leafc_age1 = 0.0;
		 if (cs->age > 10000000.0) { 
			printf("\n\n Age has not been reset for %lf years Resetting to avoid numerical issues",
						cs->age);
				cs->age=1.0;
			}
		 }

	/* update states variables */
	cs->leafc_transfer    += cdf->leafc_store_to_leafc_transfer;
	cs->frootc_transfer   += cdf->frootc_store_to_frootc_transfer;
	cs->gresp_transfer    += cdf->gresp_store_to_gresp_transfer;

	/* remaining store goes back to cpool - carbohydrate pool */
	epv->prev_leafcalloc = cs->leafc+cs->leafc_transfer;
	if (epc.veg_type == TREE){
		cs->livestemc_transfer  += cdf->livestemc_store_to_livestemc_transfer;
		cs->deadstemc_transfer  += cdf->deadstemc_store_to_deadstemc_transfer;
		cs->livecrootc_transfer += cdf->livecrootc_store_to_livecrootc_transfer;
		cs->deadcrootc_transfer += cdf->deadcrootc_store_to_deadcrootc_transfer;
	}
	
		
	/* update states variables */
	ns->leafn_transfer    += ndf->leafn_store_to_leafn_transfer;
	ns->frootn_transfer   += ndf->frootn_store_to_frootn_transfer;
	if (epc.veg_type == TREE){
		ns->livestemn_transfer  += ndf->livestemn_store_to_livestemn_transfer;
		ns->deadstemn_transfer  += ndf->deadstemn_store_to_deadstemn_transfer;
		ns->livecrootn_transfer += ndf->livecrootn_store_to_livecrootn_transfer;
		ns->deadcrootn_transfer += ndf->deadcrootn_store_to_deadcrootn_transfer;
	}


	/*--------------------------------------------------------------*/
	/*	resprout N comes from soil mineral N, then litter 1;	*/
	/*	resprout C is recorded as an input			*/
	/*--------------------------------------------------------------*/
	if (resprouted) {
		if (epc.veg_type == TREE) {
			resprout_need = (ns->npool + ns->retransn + ns->leafn + ns->leafn_store + ns->leafn_transfer
				+ ns->frootn + ns->frootn_store + ns->frootn_transfer
				+ ns->livestemn_store + ns->livestemn_transfer + ns->deadstemn_store + ns->deadstemn_transfer
				+ ns->livecrootn_store + ns->livecrootn_transfer + ns->deadcrootn_store + ns->deadcrootn_transfer
				- resprout_n0) * cover_fraction;
		}
		else {
			resprout_need = (ns->npool + ns->retransn + ns->leafn + ns->leafn_store + ns->leafn_transfer
				+ ns->frootn + ns->frootn_store + ns->frootn_transfer
				- resprout_n0) * cover_fraction;
		}
		resprout_need = max(resprout_need, 0.0);

		resprout_take = min(resprout_need, max(ns_soil->sminn, 0.0));
		ns_soil->sminn -= resprout_take;
		resprout_need -= resprout_take;

		resprout_take = min(resprout_need, max(ns_soil->nitrate, 0.0));
		ns_soil->nitrate -= resprout_take;
		resprout_need -= resprout_take;

		resprout_take = min(resprout_need, max(ns_litr->litr1n, 0.0));
		ns_litr->litr1n -= resprout_take;
		resprout_need -= resprout_take;

		if (resprout_need > ZERO)
			printf("\nWARNING: resprouting stratum %d created %g kgN/m2 (soil and litter N used up)", id, resprout_need);

		if (epc.veg_type == TREE) {
			cdf_patch->resprout_c += (cs->cpool + cs->leafc + cs->leafc_store + cs->leafc_transfer
				+ cs->frootc + cs->frootc_store + cs->frootc_transfer + cs->gresp_store + cs->gresp_transfer
				+ cs->livestemc_store + cs->livestemc_transfer + cs->deadstemc_store + cs->deadstemc_transfer
				+ cs->livecrootc_store + cs->livecrootc_transfer + cs->deadcrootc_store + cs->deadcrootc_transfer
				- resprout_c0) * cover_fraction;
		}
		else {
			cdf_patch->resprout_c += (cs->cpool + cs->leafc + cs->leafc_store + cs->leafc_transfer
				+ cs->frootc + cs->frootc_store + cs->frootc_transfer + cs->gresp_store + cs->gresp_transfer
				- resprout_c0) * cover_fraction;
		}
	}

	/* transfer excess N in npool to retransn */
	if (ns->npool > ZERO) {
		avg_cn = cs->cpool/ns->npool;	
		if (avg_cn < LIVELAB_CN) {
				excess_n = ns->npool - cs->cpool/LIVELAB_CN;
				ns->npool -= excess_n;
				ns->retransn += excess_n;
		}
	}
	
	/* for deciduous system, force leafc and frootc to exactly 0.0 on the
	last day */
	if (epc.phenology_type != EVERGREEN){
		if (ns->leafn < 1e-10)  {
			ns->leafn = 0.0;
			cs->leafc = 0.0;
		}
		if (ns->frootn < 1e-10) {
			ns->frootn = 0.0;
			cs->frootc = 0.0;
		}
	}

	return (!ok);
} /* end allocate_annual_growth */
